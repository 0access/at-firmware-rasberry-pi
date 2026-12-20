#!/usr/bin/env bash
# Test Secure Boot with your own CA in an emulator (QEMU). Needs Docker and openssl, and first: scripts/firmware.sh build-emulator
#
#   tests/secureboot.sh [build/emulator|build/emulator/pi5]     pi5: with the EDK2 of the Raspberry Pi 5
#
# It makes a root CA, an intermediate CA and signing certificates, trusts only the root, and signs with scripts/keys.sh.
# Programs with a certificate of that CA start, others do not. The same with a post-quantum root CA (ML-DSA-87) above an RSA
# intermediate CA, with ECDSA certificates (P-256, P-384, P-521), and with forged CAs that have the same names. The machines have
# an emulated TPM, to check what it gets.
#
# shellcheck source=../scripts/lib.sh
. "$(dirname "$0")/../scripts/lib.sh"
FILES=${1:-build/emulator}
require docker openssl
[ -f "$FILES/QEMU_EFI.fd" ] || die "$FILES: no build (scripts/firmware.sh build-emulator)"

test_image
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
mkdir "$dir/certs" "$dir/programs"
docker run --rm --network none "$TEST_IMAGE" cat /tftp/boot.efi > "$dir/programs/unsigned.efi"

printf 'basicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign\n' > "$dir/ca.ext"
printf 'basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=codeSigning\n' > "$dir/leaf.ext"
# cert <name> <issuer> <ca|leaf> <bits of RSA, or an elliptic curve> [common name]
cert() {
  if [[ $4 == [0-9]* ]]; then openssl genrsa -out "$dir/$1.key" "$4" 2>/dev/null
  else openssl ecparam -name "$4" -genkey -noout -out "$dir/$1.key"; fi
  openssl req -new -key "$dir/$1.key" -subj "/CN=test ${5:-$1}" -out "$dir/$1.csr" 2>/dev/null
  local issuer=(-CA "$dir/$2.crt" -CAkey "$dir/$2.key" -CAcreateserial)
  [ "$1" != "$2" ] || issuer=(-signkey "$dir/$1.key")
  openssl x509 -req -sha256 -days 30 -in "$dir/$1.csr" "${issuer[@]}" -extfile "$dir/$3.ext" -out "$dir/$1.crt" 2>/dev/null
}
cert root root ca 4096
cert intermediate root ca 2048
cert first intermediate leaf 2048
cert second intermediate leaf 2048
cert stranger stranger ca 2048
# in the container, as the openssl of macOS has no ML-DSA
docker run --rm -i --network none "$TEST_IMAGE" bash -s < tests/pqc-inside.sh | tar -xf - -C "$dir"
cert pqc pqc-intermediate leaf 2048
cert forged forged-intermediate leaf 2048
cat "$dir/pqc.crt" "$dir/pqc-intermediate.crt" "$dir/pqc-root.crt" > "$dir/pqc-chain.crt"
# every curve signs a certificate and a program
cert ec-root ec-root ca secp521r1
cert ec-intermediate ec-root ca secp384r1
cert p256 ec-intermediate leaf prime256v1
cert p384 ec-intermediate leaf secp384r1
cert p521 ec-root leaf secp521r1
cert ec-forged-root ec-forged-root ca secp521r1 ec-root
cert ec-forged ec-forged-root leaf prime256v1
cat "$dir/p256.crt" "$dir/ec-intermediate.crt" > "$dir/p256-chain.crt"
cat "$dir/p384.crt" "$dir/ec-intermediate.crt" > "$dir/p384-chain.crt"
cert k1 k1 ca secp256k1
cat "$dir/forged.crt" "$dir/forged-intermediate.crt" > "$dir/forged-chain.crt"
for name in first second; do cat "$dir/$name.crt" "$dir/intermediate.crt" > "$dir/$name-chain.crt"; done
openssl x509 -in "$dir/root.crt" -outform DER -out "$dir/root.der"

export SECURE_BOOT_PK=$dir/root.der SECURE_BOOT_KEK=$dir/pqc-root.crt SECURE_BOOT_DB="$dir/root.crt $dir/ec-root.crt $dir/pqc-root.crt"
# sign <program> <key> <certificate file>
sign() { SIGNING_KEY=$dir/$2.key SIGNING_CERT=$dir/$3.crt scripts/keys.sh sign "$dir/programs/unsigned.efi" "$dir/programs/$1.efi"; }
refuses() { if sign "$@" > "$dir/out" 2>&1; then die "keys.sh signs with $3.crt"; fi; grep -q "$4" "$dir/out" || die "$(cat "$dir/out")"; }
sign first first first-chain >/dev/null
sign second second second-chain >/dev/null
sign pqc pqc pqc-chain >/dev/null
sign p256 p256 p256-chain >/dev/null
sign p384 p384 p384-chain >/dev/null
sign p521 p521 p521 >/dev/null
SECURE_BOOT_DB=$dir/stranger.crt sign stranger stranger stranger >/dev/null
SECURE_BOOT_DB=$dir/forged-root.crt sign forged forged forged-chain >/dev/null
ok "keys.sh: signs with a certificate of the CA"
refuses no first first 'intermediate CA missing'
refuses no stranger stranger 'not issued by'
refuses no forged forged-chain 'not issued by'
SECURE_BOOT_DB=$dir/ec-forged-root.crt sign ec-forged ec-forged ec-forged >/dev/null
refuses no ec-forged ec-forged 'not issued by'
refuses no second first-chain 'does not belong'
ok "keys.sh: refuses a missing intermediate CA, another CA, a forged CA, and a wrong key"
no_build() { if scripts/firmware.sh build rpi3 secure-boot > "$dir/out" 2>&1; then die "builds"; fi; grep -q "$1" "$dir/out" || die "$(cat "$dir/out")"; }
SECURE_BOOT_DB=$dir/other-root.crt no_build 'or ML-DSA-87 for a CA'
SECURE_BOOT_DB="$dir/pqc-root.crt $dir/forged-root.crt" no_build 'only 10000 fit'
SECURE_BOOT_DB=$dir/k1.crt no_build 'P-256, P-384 or P-521'
ok "firmware.sh: refuses a certificate with ML-DSA-65 or another curve, and more than fits"

secure_boot_certs "$dir/certs"
COPYFILE_DISABLE=1 tar --no-xattrs -cf - -C "$FILES" QEMU_EFI.fd QEMU_VARS.fd -C "$dir" certs programs -C "$ROOT/builder" secure.sh |
  docker run --rm -i --network none -e "LIMIT=${BOOT_TIMEOUT:-60}" "$TEST_IMAGE" secureboot || die "Secure Boot test failed"
ok "Secure Boot"

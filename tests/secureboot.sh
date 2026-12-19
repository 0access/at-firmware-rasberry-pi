#!/usr/bin/env bash
# Test Secure Boot with your own CA in an emulator (QEMU). Needs Docker and openssl, and first: scripts/firmware.sh build-emulator
#
# It makes a root CA, an intermediate CA and signing certificates, trusts only the root, and signs with scripts/keys.sh.
# Programs with a certificate of that CA start, others do not. The machines have an emulated TPM, to check what it gets.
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
# cert <name> <issuer> <ca|leaf> <bits>
cert() {
  openssl req -newkey "rsa:$4" -nodes -subj "/CN=test $1" -keyout "$dir/$1.key" -out "$dir/$1.csr" 2>/dev/null
  local issuer=(-CA "$dir/$2.crt" -CAkey "$dir/$2.key" -CAcreateserial)
  [ "$1" != "$2" ] || issuer=(-signkey "$dir/$1.key")
  openssl x509 -req -sha256 -days 30 -in "$dir/$1.csr" "${issuer[@]}" -extfile "$dir/$3.ext" -out "$dir/$1.crt" 2>/dev/null
}
cert root root ca 4096
cert intermediate root ca 2048
cert first intermediate leaf 2048
cert second intermediate leaf 2048
cert stranger stranger ca 2048
for name in first second; do cat "$dir/$name.crt" "$dir/intermediate.crt" > "$dir/$name-chain.crt"; done
openssl x509 -in "$dir/root.crt" -outform DER -out "$dir/root.der"

export SECURE_BOOT_PK=$dir/root.der SECURE_BOOT_KEK=$dir/root.crt SECURE_BOOT_DB=$dir/root.crt
# sign <program> <key> <certificate file>
sign() { SIGNING_KEY=$dir/$2.key SIGNING_CERT=$dir/$3.crt scripts/keys.sh sign "$dir/programs/unsigned.efi" "$dir/programs/$1.efi"; }
refuses() { if sign "$@" > "$dir/out" 2>&1; then die "keys.sh signs with $3.crt"; fi; grep -q "$4" "$dir/out" || die "$(cat "$dir/out")"; }
sign first first first-chain >/dev/null
sign second second second-chain >/dev/null
SECURE_BOOT_DB=$dir/stranger.crt sign stranger stranger stranger >/dev/null
ok "keys.sh: signs with a certificate of the CA"
refuses no first first 'intermediate CA missing'
refuses no stranger stranger 'not issued by'
refuses no second first-chain 'does not belong'
ok "keys.sh: refuses a missing intermediate CA, another CA, and a wrong key"

secure_boot_certs "$dir/certs"
COPYFILE_DISABLE=1 tar --no-xattrs -cf - -C "$FILES" QEMU_EFI.fd QEMU_VARS.fd -C "$dir" certs programs -C "$ROOT/builder" secure.sh |
  docker run --rm -i --network none -e "LIMIT=${BOOT_TIMEOUT:-60}" "$TEST_IMAGE" secureboot || die "Secure Boot test failed"
ok "Secure Boot"

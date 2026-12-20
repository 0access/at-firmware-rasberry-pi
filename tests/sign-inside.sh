#!/bin/bash
# Runs in a container for scripts/keys.sh sign. Input: the key and the certificates (two lines of base64), then the program.
set -euo pipefail
fail() { echo "ERROR $*" >&2; exit 1; }
cd "$(mktemp -d)"
umask 077
read -r key; read -r certs
base64 -d <<< "$key" > private.key; base64 -d <<< "$certs" > certs.tar; tar -xf certs.tar
cat > in.efi
[ -s private.key ] || fail "SIGNING_KEY: not a private key, or a wrong passphrase"
! grep -q 'Public Key Algorithm: ML-DSA' <<< "$(openssl x509 -in sign-1.crt -noout -text)" ||
  fail "SIGNING_CERT: ML-DSA is only for a CA. Programs need a signature with RSA or ECDSA"
[ "$(openssl pkey -in private.key -pubout 2>/dev/null)" = "$(openssl x509 -in sign-1.crt -noout -pubkey)" ] ||
  fail "SIGNING_CERT: the first certificate does not belong to SIGNING_KEY"
# UEFI does the same check when it starts the program. It does not look at dates.
cat db-*.crt > db; cat sign-*.crt > chain
openssl verify -no_check_time -partial_chain -purpose any -trusted db -untrusted chain sign-1.crt >/dev/null 2>&1 ||
  fail "SIGNING_CERT: not issued by a certificate in SECURE_BOOT_DB. Is an intermediate CA missing in SIGNING_CERT?"
args=()
rm sign-1.crt
cat sign-*.crt > others 2>/dev/null && args=(--addcert others)
openssl x509 -in chain -out first.crt
sbsign --key private.key --cert first.crt "${args[@]}" --output out.efi in.efi >&2
cat out.efi

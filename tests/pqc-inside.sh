#!/bin/bash
# Runs in a container for tests/secureboot.sh: make a root CA with ML-DSA-87 and an RSA intermediate CA below it, and a second pair
# with the same names but other keys. Also one with ML-DSA-65, which EDK2 does not have. Output: a tar file.
set -euo pipefail
cd "$(mktemp -d)"
printf 'basicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign\n' > ca.ext
for name in pqc forged; do
  openssl req -x509 -newkey ML-DSA-87 -nodes -subj "/CN=test pqc root" -days 30 -keyout $name-root.key -out $name-root.crt \
    -addext basicConstraints=critical,CA:TRUE -addext keyUsage=critical,keyCertSign
  openssl req -newkey rsa:2048 -nodes -subj "/CN=test pqc intermediate" -keyout $name-intermediate.key -out $name.csr
  openssl x509 -req -sha256 -days 30 -in $name.csr -CA $name-root.crt -CAkey $name-root.key -CAcreateserial \
    -extfile ca.ext -out $name-intermediate.crt
done 2>/dev/null
openssl req -x509 -newkey ML-DSA-65 -nodes -subj "/CN=test other" -keyout other.key -out other-root.crt 2>/dev/null
tar -cf - ./*-root.crt ./*-intermediate.crt ./*-intermediate.key

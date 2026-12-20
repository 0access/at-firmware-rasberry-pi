#!/bin/bash
# Runs in the container of tests/secureboot.sh, with the CA that it made.
set -euo pipefail
cd "$(mktemp -d)"
tar -xf -
truncate -s 64M QEMU_EFI.fd QEMU_VARS.fd
# put the certificates in the settings with the script of the build
mkdir /files
mv QEMU_VARS.fd /files/RPI_EFI.fd; mv certs /certs
SECURE_BOOT=1 SIGNED_BOOT=0 bash secure.sh 2>/dev/null
mv /files/RPI_EFI.fd QEMU_VARS.fd

# machine <program>: print "started", "refused" or "nothing"
machine() {
  local result=nothing s pid
  cp QEMU_VARS.fd "$1.fd"; : > "$1.log"
  mkdir "$1" "$1.state"; cp "programs/$1.efi" "$1/boot.efi"
  swtpm_setup --tpm2 --tpmstate "$1.state" --pcr-banks sha256 > "$1.setup"
  swtpm socket --tpm2 --tpmstate "dir=$1.state" --ctrl "type=unixio,path=$1.sock" --log "file=$1.swtpm,level=20" 2>/dev/null &
  for _ in {1..50}; do [ -S "$1.sock" ] && break; sleep .1; done
  # lpa2=off: the EDK2 of the Raspberry Pi 5 stops on a processor with that. The boards do not have it
  qemu-system-aarch64 -M virt -cpu max,lpa2=off -m 1G -display none -no-reboot -monitor none -serial "file:$1.log" \
    -drive if=pflash,format=raw,readonly=on,file=QEMU_EFI.fd -drive "if=pflash,format=raw,file=$1.fd" \
    -chardev "socket,id=tpm,path=$1.sock" -tpmdev emulator,id=tpm,chardev=tpm -device tpm-tis-device,tpmdev=tpm \
    -netdev "user,id=net,tftp=$1,bootfile=boot.efi" -device virtio-net-pci,netdev=net,romfile= > "$1.qemu" 2>&1 &
  pid=$!
  for ((s = 0; s < LIMIT; s++)); do
    if grep -aq NETBOOT-OK "$1.log"; then result=started; break; fi
    if grep -aq "doesn't pass verification" "$1.log"; then result=refused; break; fi
    kill -0 $pid 2>/dev/null || break
    sleep 1
  done
  kill $pid 2>/dev/null || true
  echo "$result" > "$1.result"
  tpm-replay "$1.swtpm" > "$1.tpm"
}
# five at a time
for name in first second pqc p256 p384; do machine $name & done
wait
for name in p521 stranger forged ec-forged unsigned; do machine $name & done
wait
failed=0
for want in first:started second:started pqc:started p256:started p384:started p521:started stranger:refused forged:refused ec-forged:refused unsigned:refused; do
  name=${want%:*} result=$(cat "${want%:*}.result")
  if [ "$result" = "${want#*:}" ]; then echo "OK    $name program: $result"
  else
    echo "FAIL  $name program: $result"; failed=1
    tr -d '\000\r' < "$name.log" | sed 's/\x1b\[[0-9;?]*[A-Za-z]//g' | grep -a . | grep -avE '^VirtioInput|^Loading|^add-symbol|^Install|^Protect|^  - 0x' | tail -25
  fi
done
# PCR 7 has the CA and not the certificate, so a secret that is bound to it still works with a new signing certificate
pcr() { sed -n "s/^pcr $2 //p" "$1.tpm"; }
if [ -n "$(pcr first 7)" ] && [ "$(pcr first 7)" = "$(pcr second 7)" ] && [ "$(pcr first 4)" != "$(pcr unsigned 4)" ]; then
  echo "OK    TPM: PCR 7 is the same for two certificates of the CA"
else echo "FAIL  TPM: PCR 7 is not the same for two certificates of the CA"; failed=1; fi
exit $failed

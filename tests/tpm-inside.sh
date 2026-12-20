#!/bin/bash
# Runs in the container of tests/tpm.sh.
# shellcheck disable=SC2317,SC2329  # check calls the functions (older versions: SC2317)
set -euo pipefail
cd "$(mktemp -d)"
tar -xf -
truncate -s 64M QEMU_EFI.fd QEMU_VARS.fd
failed=0

# The driver only needs these headers to exist: tpm-spi.c has what is in them
for h in Uefi Rp1 IndustryStandard/{Bcm2836,Bcm2836Gpio,Bcm2712,Bcm2712Pcie,Pci} Library/{GpioLib,IoLib,PciSegmentLib,TimerLib,BaseLib,BaseMemoryLib,DebugLib,PcdLib,Tpm2DeviceLib}; do
  install -D /dev/null "include/$h.h"
done
for bus in "" RP1; do
  gcc -Wall -Werror -Wno-comment -fsanitize=address,undefined -Iinclude ${bus:+"-D$bus"} -o "tpm-spi$bus" tpm-spi.c
done
# new_tpm <folder>: with the same hash algorithms as the SLB9670 of the Compute Blade
new_tpm() { mkdir "$1"; swtpm_setup --tpm2 --tpmstate "$1" --pcr-banks sha1,sha256 > "$1/setup" 2>&1 || { cat "$1/setup"; return 1; }; }
for bus in "" RP1; do
  new_tpm "spi$bus"
  swtpm socket --tpm2 --tpmstate "dir=spi$bus" --server "type=unixio,path=spi$bus.sock" --flags not-need-init &
  for _ in {1..50}; do [ -S "spi$bus.sock" ] && break; sleep .1; done
  "./tpm-spi$bus" "$PWD/spi$bus.sock" || failed=1
done

mkdir normal again other
cp /tftp/boot.efi normal/; cp /tftp/boot.efi again/
# another program: the same one, with one letter changed in its text
sed 's/NETBOOT-OK/NETBOOT-OJ/' /tftp/boot.efi > other/boot.efi
cmp -s normal/boot.efi other/boot.efi && { echo "FAIL  the two programs are the same"; exit 1; }

# machine <name>: start from the network with a new TPM; the result is in <name>.tpm
machine() {
  local s pid
  new_tpm "$1.state"; cp QEMU_VARS.fd "$1.fd"; : > "$1.log"
  swtpm socket --tpm2 --tpmstate "dir=$1.state" --ctrl "type=unixio,path=$1.sock" --log "file=$1.swtpm,level=20" &
  for _ in {1..50}; do [ -S "$1.sock" ] && break; sleep .1; done
  # lpa2=off: the EDK2 of the Raspberry Pi 5 stops on a processor with that. The boards do not have it
  qemu-system-aarch64 -M virt -cpu max,lpa2=off -m 1G -display none -no-reboot -monitor none -serial "file:$1.log" \
    -drive if=pflash,format=raw,readonly=on,file=QEMU_EFI.fd -drive "if=pflash,format=raw,file=$1.fd" \
    -chardev "socket,id=tpm,path=$1.sock" -tpmdev emulator,id=tpm,chardev=tpm -device tpm-tis-device,tpmdev=tpm \
    -netdev "user,id=net,tftp=$1,bootfile=boot.efi" -device virtio-net-pci,netdev=net,romfile=,mac=52:54:00:00:00:0a > "$1.qemu" 2>&1 &
  pid=$!
  for ((s = 0; s < LIMIT; s++)); do
    ! grep -aq 'NETBOOT-O[JK]' "$1.log" || break
    kill -0 $pid 2>/dev/null || break
    sleep 1
  done
  kill $pid 2>/dev/null || true
  tpm-replay "$1.swtpm" > "$1.tpm"
}
machine normal & one=$!; machine again & two=$!; machine other & three=$!
wait $one $two $three

check() { if "${@:2}"; then echo "OK    $1"; else echo "FAIL  $1"; failed=1; fi; }
pcr() { sed -n "s/^pcr $2 //p" "$1.tpm"; }
same() { [ -n "$(pcr normal "$2")" ] && [ "$(pcr normal "$2")" = "$(pcr "$1" "$2")" ]; }
differs() { [ -n "$(pcr "$1" "$2")" ] && [ "$(pcr normal "$2")" != "$(pcr "$1" "$2")" ]; }
# the digest of a program for PCR 4 is the one that Secure Boot signs
measured() { grep -qix "digest 4 $(pesign_digest "$1/boot.efi")" "$1.tpm"; }
pesign_digest() { python3 -c 'import sys; from virt.peutils import pesign; import pefile; print(pesign.pe_authenticode_hash(pefile.PE(sys.argv[1])).hex())' "$1"; }
no_errors() { ! grep -vE '^(digest|pcr|algorithms) | 0x0$' normal.tpm; }

for name in normal again other; do check "$name: the program starts" grep -aq 'NETBOOT-O[JK]' "$name.log"; done
check "the TPM is started once" test "$(grep -c '^startup 0x0$' normal.tpm)" = 1
check "all digests have the algorithms of the TPM, SHA-1 and SHA-256" test "$(grep "^algorithms" normal.tpm)" = "algorithms 0x4,0xb"
check "no command of the firmware fails" no_errors
check "the firmware is measured in PCR 0" test "$(grep -c '^digest 0 ' normal.tpm)" -ge 3
check "the program is measured in PCR 4" measured normal
check "the other program too" measured other
for n in 0 1 2 3 4 5 6 7; do check "PCR $n: the same after a second start" same again $n; done
check "PCR 4: another value for another program" differs other 4
check "PCR 0: not changed by that" same other 0
check "PCR 7: not changed by that" same other 7
check "the platform hierarchy is off" grep -qx 'hierarchy 0x0' normal.tpm
if [ $failed = 1 ]; then
  cat normal.tpm; tail -3 normal.qemu
  tr -d '\000\r' < normal.log | grep -aiE 'tpm|tcg|assert|exception' | head -30
fi
exit $failed

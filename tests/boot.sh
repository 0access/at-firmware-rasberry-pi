#!/usr/bin/env bash
# Start the Raspberry Pi 3 build in an emulator (QEMU) and wait for the boot prompt of UEFI. Needs Docker.
# This is not possible for the other boards: see docs/boards.md.
#
#   tests/boot.sh [release][-secure-boot][-tpm]
#
# A debug build stops here, as the emulated GPU reports an impossible date: "ASSERT [PlatformSmbiosDxe]". Hardware does not.
#
# BOOT_TIMEOUT: seconds to wait, default 60
# shellcheck source=../scripts/lib.sh
. "$(dirname "$0")/../scripts/lib.sh"
FILES=build/rpi3/${1:-release}/files
require docker
[ -f "$FILES/RPI_EFI.fd" ] || die "$FILES: no build (scripts/firmware.sh build rpi3)"

test_image
# The loader devices do what the GPU does on the hardware: firmware at 0, device tree behind it
# shellcheck disable=SC2016  # the container expands it
COPYFILE_DISABLE=1 tar --no-xattrs -C "$FILES" -cf - RPI_EFI.fd bcm2710-rpi-3-b.dtb |
  docker run --rm -i --network none -e "LIMIT=${BOOT_TIMEOUT:-60}" "$TEST_IMAGE" bash -euc '
    cd /tmp; tar -xf -; touch serial
    qemu-system-aarch64 -M raspi3b -display none -monitor none -serial null -serial file:serial \
      -device loader,file=RPI_EFI.fd,addr=0x0,force-raw=on \
      -device loader,file=bcm2710-rpi-3-b.dtb,addr=0x1f0000,force-raw=on > qemu.log 2>&1 &
    for ((s = 0; s < LIMIT; s++)); do
      ! tr -d "\000" < serial | grep -aq "Synchronous Exception" || break
      ! tr -d "\000" < serial | grep -aq "ESC (setup)" || exit 0
      sleep 1
    done
    cat qemu.log; tr -d "\000\r" < serial | tail -25; exit 1' || die "rpi3: no boot prompt"
ok "rpi3: UEFI starts, up to the boot prompt"

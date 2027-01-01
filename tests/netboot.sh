#!/usr/bin/env bash
# Test the network boot in an emulator (QEMU). Needs Docker, and first: scripts/firmware.sh build-emulator
#
# QEMU cannot boot a Raspberry Pi from the network, so this uses the standard arm64 machine of QEMU, with the boot manager
# of the Raspberry Pi and our patch. Nobody presses a key, and a restart counts as a failure. It tests that:
#
#   1. a board without settings starts from the network       https://github.com/pftf/RPi4/issues/131
#   2. another board can use the settings of the first one    https://github.com/pftf/RPi4/issues/59
#   3. a USB network adapter that appears late is found, and UEFI tries to boot from it
#   4. our drivers for the Ethernet ports of the Raspberry Pi 3B, 3B+ and 5 (builder/network) start it from the network. The
#      chips of the 3B and 3B+ are played by usb-lan.py. For the 5 QEMU has another board with the same controller; what
#      belongs to the RP1 chip around it (clocks, reset of the PHY) cannot be tested like this
#   5. the boot order of the build (BOOT_ORDER): the network before an NVMe disk with a system on it, and that disk when the network
#      has nothing. And the other way around with the other order, also with the settings that were saved with the first one
#
# BOOT_TIMEOUT: seconds to wait for each machine, default 90
# shellcheck source=../scripts/lib.sh
. "$(dirname "$0")/../scripts/lib.sh"
FILES=${1:-build/emulator}
require docker
[ -f "$FILES/QEMU_EFI_NVME.fd" ] || die "$FILES: no build (scripts/firmware.sh build-emulator)"

test_image
# The files go in through tar, so that it also works when Docker does not see this folder (devcontainer)
COPYFILE_DISABLE=1 tar --no-xattrs -C "$FILES" -cf - QEMU_EFI.fd QEMU_EFI_NVME.fd QEMU_VARS.fd VERSAL_EFI.fd |
  docker run --rm -i --network none -e "LIMIT=${BOOT_TIMEOUT:-90}" "$TEST_IMAGE" netboot || die "network boot failed"
ok "network boot"

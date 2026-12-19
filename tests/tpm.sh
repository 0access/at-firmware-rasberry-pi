#!/usr/bin/env bash
# Test the support for a TPM, with an emulated TPM (swtpm). Needs Docker, and first: scripts/firmware.sh build-emulator
#
#   1. the drivers for the SPI bus of the Raspberry Pi 3 and 4, and of the 5, against a simulated bus
#   2. in QEMU: the firmware measures itself and what it starts. The same start gives the same values, another program gives
#      another value in PCR 4
#
# shellcheck source=../scripts/lib.sh
. "$(dirname "$0")/../scripts/lib.sh"
FILES=${1:-build/emulator}
require docker
[ -f "$FILES/QEMU_EFI.fd" ] || die "$FILES: no build (scripts/firmware.sh build-emulator)"

test_image
COPYFILE_DISABLE=1 tar --no-xattrs -cf - -C "$FILES" QEMU_EFI.fd QEMU_VARS.fd -C "$ROOT/builder/tpm/Tpm2DeviceLib" Spi.c Rp1Spi.c Tis.c Tis.h \
  -C "$ROOT/tests" tpm-spi.c |
  docker run --rm -i --network none -e "LIMIT=${BOOT_TIMEOUT:-60}" "$TEST_IMAGE" tpm || die "TPM test failed"
ok "TPM"

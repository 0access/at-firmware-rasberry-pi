#!/usr/bin/env bash
# Test the device trees of a board that has an overlay of ours (builder/devicetree): the kernel of Raspberry Pi and the
# standard one have to find what they look for. Needs Docker, and a build. It does not start a kernel: nothing emulates a
# Raspberry Pi 5.
#
#   tests/device-tree.sh <board> [release|debug][-<option>...]
# shellcheck source=../scripts/lib.sh
. "$(dirname "$0")/../scripts/lib.sh"
[ $# -ge 1 ] || usage 1
load_board "$1"
[ -n "$DEVICE_TREE_OVERLAY" ] || die "$BOARD has no DEVICE_TREE_OVERLAY"
FILES=build/$BOARD/${2:-release}/files
require docker
[ -f "$FILES/RPI_EFI.fd" ] || die "$FILES: no build (scripts/firmware.sh build $BOARD)"
config() { sed -n "s/^$1=//p" "$FILES/config.txt"; }
limit=$(( $(config device_tree_end) - $(config device_tree_address) ))
tpm=''; [[ ${2:-} != *-tpm* ]] || tpm=1

test_image
read -ra dtb <<< "$DTB_FILES"
COPYFILE_DISABLE=1 tar --no-xattrs -cf - -C "$FILES" "${dtb[@]}" -C "$PWD/$FILES/overlays" "$DEVICE_TREE_OVERLAY.dtbo" \
  -C "$ROOT/builder/devicetree" Rp1Ethernet.c -C "$ROOT/tests" device-tree.c |
  docker run --rm -i --network none -e "OVERLAY=$DEVICE_TREE_OVERLAY" -e "LIMIT=$limit" -e "TPM=$tpm" "$TEST_IMAGE" device-tree || die "$BOARD: device tree test failed"
ok "$BOARD: device trees"

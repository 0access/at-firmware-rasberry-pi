#!/usr/bin/env bash
# Check the pins and the board definitions. Takes a second and needs no Docker.
# shellcheck disable=SC2317,SC2329  # check calls the functions (older versions: SC2317)
# shellcheck source=../scripts/lib.sh
. "$(dirname "$0")/../scripts/lib.sh"

failed=0
check() { if "${@:2}"; then ok "$1"; else echo "FAIL  $1"; failed=1; fi; }
is_source() { [[ $(pin "$1") =~ ^[A-Za-z0-9._-]+/[A-Za-z0-9._-]+@[0-9a-f]{40}$ ]]; }
is_number() { [[ $1 =~ ^0x[0-9a-f]+$ ]]; }
config() { sed -n "s/^$1=//p" "boards/$BOARD/config.txt"; }
valid_settings() { [[ "$SETTINGS " =~ ^([A-Za-z0-9]+=(0x[0-9a-fA-F]+|[0-9]+)\ )*$ ]]; }
refuses() { ! scripts/firmware.sh "$@" >/dev/null 2>&1; }
# lists_exactly: "list" shows every board folder
lists_exactly() { [ "$(scripts/firmware.sh list | cut -d' ' -f1)" = "$(find boards -mindepth 1 -maxdepth 1 -type d | cut -d/ -f2 | sort)" ]; }
# TF-A gets the address of the device tree at build time: it has to be the one in config.txt
same_dtb_address() {
  local built
  built=$(sed -nE 's/.*RPI3_PRELOADED_DTB_BASE=([^ ]*).*/\1/p' <<< "$TFA_FLAGS")
  (( built == $(config device_tree_address) ))
}

check "versions.env: base image pinned by digest" test "${BASE_DEBIAN#*@sha256:}" != "$BASE_DEBIAN"
while read -r key; do check "versions.env: $key" is_source "$key"; done < <(grep -v BASE_DEBIAN versions.env | sed -n 's/=.*//p' | grep -v '^#')
check "every board folder is a board" lists_exactly
for board in $(board_names); do
  load_board "$board"
  for key in "${SOURCES}_EDK2" "${SOURCES}_PLATFORMS" "${SOURCES}_NON_OSI" "$DTB_SOURCE"; do check "$board: source $key" is_source "$key"; done
  check "$board: loads RPI_EFI.fd" test "$(config armstub)" = RPI_EFI.fd
  for key in device_tree_address device_tree_end; do check "$board: $key" is_number "$(config "$key")"; done
  check "$board: settings" valid_settings
  [ -z "$NETWORK_DRIVER" ] || check "$board: network driver" test -f "builder/network/$NETWORK_DRIVER/$NETWORK_DRIVER.inf"
  [ -z "$TPM_OVERLAY" ] || check "$board: TPM driver" test -f "builder/tpm/Tpm2DeviceLib/Tpm2DeviceLib$TPM_BUS.inf"
  [ -z "$TFA_FLAGS" ] || check "$board: TF-A and config.txt agree on the device tree" same_dtb_address
done
no_licence() { ! find builder -type f \( -name '*.[ch]' -o -name '*.inf' \) -exec grep -L 'SPDX-License-Identifier: BSD-2-Clause-Patent' {} + | grep .; }
check "every driver file names the licence" no_licence
check "refuses an unknown board" refuses build rpi99
check "refuses a path as board" refuses build ../boards/rpi3
check "refuses an unknown option" refuses build rpi3 fast
check "refuses signed boot on a board that cannot check it" refuses build rpi3 signed-boot
no_cert() { ! env SECURE_BOOT_PK=README.md scripts/firmware.sh build rpi3 secure-boot 2>/dev/null; }
check "refuses a file without a certificate" no_cert
check "refuses a logo that does not exist" env LOGO=/nothing.png bash -c '! scripts/firmware.sh build rpi3 2>/dev/null'
check "refuses a version with special characters" env VERSION='1"; x' bash -c '! scripts/firmware.sh build rpi3 2>/dev/null'
exit $failed

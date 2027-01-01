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
  check "$board: boot order" valid_boot_order
  [ -z "$NETWORK_DRIVER" ] || check "$board: network driver" test -f "builder/network/$NETWORK_DRIVER/$NETWORK_DRIVER.inf"
  [ -z "$DEVICE_TREE_OVERLAY" ] || check "$board: device tree overlay" test -f "builder/devicetree/$DEVICE_TREE_OVERLAY.dts"
  [ -z "$TPM_OVERLAY" ] || check "$board: TPM driver" test -f "builder/tpm/Tpm2DeviceLib/Tpm2DeviceLib$TPM_BUS.inf"
  [ -z "$TFA_FLAGS" ] || check "$board: TF-A and config.txt agree on the device tree" same_dtb_address
done
no_licence() { ! find builder -type f \( -name '*.[ch]' -o -name '*.inf' -o -name '*.dts' \) -exec grep -L 'SPDX-License-Identifier: BSD-2-Clause-Patent' {} + | grep .; }
check "every driver file names the licence" no_licence
check "refuses an unknown board" refuses build rpi99
boot_order_is_valid() { (BOOT_ORDER=$1; valid_boot_order); }
check "another boot order, and a part of the devices" boot_order_is_valid "nvme network"
boot_order_of_the_board() {
  ( export BOOT_ORDER_RPI4="usb network" BOOT_ORDER_RPI5="nvme sd"
    load_board rpi4 && [ "$BOOT_ORDER" = "usb network" ] && load_board rpi5 && [ "$BOOT_ORDER" = "nvme sd" ] )
}
check "the boot order of .env is for one board" boot_order_of_the_board
check "a wrong boot order stops the build" env BOOT_ORDER_RPI4="network disk" bash -c '! scripts/firmware.sh build rpi4 2>/dev/null'
boot_order_is_refused() { ! boot_order_is_valid "$1"; }
for order in "" "network disk" "network usb network" "network,usb"; do check "refuses the boot order '$order'" boot_order_is_refused "$order"; done
check "refuses a path as board" refuses build ../boards/rpi3
check "refuses an unknown option" refuses build rpi3 fast
check "refuses signed boot on a board that cannot check it" refuses build rpi3 signed-boot
no_cert() { ! env SECURE_BOOT_PK=README.md scripts/firmware.sh build rpi3 secure-boot 2>/dev/null; }
check "refuses a file without a certificate" no_cert
check "refuses a logo that does not exist" env CUSTOM_BOOT_LOGO=/nothing.png bash -c '! scripts/firmware.sh build rpi3 2>/dev/null'
check "refuses a version with special characters" env VERSION='1"; x' bash -c '! scripts/firmware.sh build rpi3 2>/dev/null'

# keys.sh writes in the root of the repository, so it runs in a copy
copy=$(mktemp -d)
trap 'rm -rf "$copy"' EXIT
cp -R scripts boards versions.env .env.example "$copy/"
makes_keys() {
  rm -rf "$copy/keys"
  "$copy/scripts/keys.sh" create "$1" >/dev/null && grep -q "$2" <<< "$(openssl x509 -in "$copy/keys/db.crt" -noout -text)"
}
while read -r type text; do check "keys.sh makes $type keys" makes_keys "$type" "$text"; done <<'EOF'
rsa rsaEncryption
p256 prime256v1
p384 secp384r1
p521 secp521r1
EOF
check "keys.sh refuses another type" bash -c '! "$0/scripts/keys.sh" create p512 >/dev/null 2>&1' "$copy"

# version.sh reads the tags, so it gets a repository of its own
git -C "$copy" init -q
git -C "$copy" -c user.name=test -c user.email=test@localhost -c commit.gpgsign=false commit -q --allow-empty -m test
tags() { local tag; for tag in "$@"; do git -C "$copy" -c tag.gpgsign=false tag "$tag"; done; }
version_is() { [ "$("$copy/scripts/version.sh" "$1")" = "$2" ]; }
check "the first release of a month has index 0" version_is 2026.12 2026.12.0
tags 2026.12.0 2026.12.9 2026.12.10
check "the next release is one higher, also after 9" version_is 2026.12 2026.12.11
tags 202611-6
check "a tag in the old form counts too" version_is 2026.11 2026.11.7
tags v1 2027.1.x 2027.1.5-rc 2027.1.07 2027.10.4 backup/2027.1.3
check "other tags do not count for the version" version_is 2027.1 2027.1.0
check "the month has no leading zero" version_is 2027.01 2027.1.0
check "version.sh refuses a wrong month" bash -c '! "$0/scripts/version.sh" 202613 >/dev/null 2>&1' "$copy"

# changed.sh compares with the last release
release=$(mktemp -d)
cp -R scripts boards versions.env LICENSE "$release/"
in_release() { git -C "$release" -c user.name=test -c user.email=test@localhost -c commit.gpgsign=false -c tag.gpgsign=false "$@"; }
commit() { in_release add -A && in_release commit -q --allow-empty -m test; }
changed_is() { [ "$("$release/scripts/changed.sh")" = "$1" ]; }
in_release init -q; commit
check "without a release the firmware is new" changed_is true
in_release tag 202612-9; echo >> "$release/versions.env"; commit; in_release tag 2026.12.10
mkdir "$release/docs"; echo text > "$release/docs/a.md"; commit
check "a change of the documentation is not a new firmware" changed_is false
echo '# text' >> "$release/boards/rpi4/config.txt"; commit
check "a change of a board is a new firmware" changed_is true
rm -rf "$release"
# every file that the Dockerfile copies is in the list of changed.sh
in_list_of_changed() {
  local path
  while read -r path; do
    case $path in boards/*|builder/*|LICENSE) ;; *) echo "$path"; return 1 ;; esac
  done < <(sed -nE 's/^COPY ([^-][^ ]*) .*/\1/p' builder/Dockerfile)
  grep -q '^INPUTS=(boards builder versions.env LICENSE ' scripts/changed.sh
}
check "changed.sh knows everything that goes into the firmware" in_list_of_changed
release_job() { sed -n '/^  release:/,$p' .github/workflows/build.yml; }
builds_nothing() { ! release_job | grep -E 'firmware\.sh|docker|checkout'; }
check "the release job builds nothing" builds_nothing

# a check that the ruleset requires but the workflow does not run blocks every merge
workflow_checks() {
  local workflow=.github/workflows/build.yml
  { echo validate; echo emulator; echo names
    sed -n 's/^ *board: \[\(.*\)\]$/\1/p' "$workflow" | tr -d ' ' | tr , '\n'
    awk '/- board:/ { board = $3 } /option:/ && board { print board "-" $2; board = "" }' "$workflow"
  } | sort
}
same_checks() { [ "$(workflow_checks)" = "$(sed -n 's/.*"context": "\(.*\)",*$/\1/p' .github/rulesets/protect-main.json | sort)" ]; }
check "the ruleset of main requires every build of the workflow" same_checks
names() { tests/names.sh "$1" "$2" >/dev/null 2>&1; }
while IFS='|' read -r want branch title; do
  if [ "$want" = ok ]; then check "names: $branch, $title" names "$branch" "$title"
  else check "names: refuses $branch, $title" bash -c '! tests/names.sh "$0" "$1" >/dev/null 2>&1' "$branch" "$title"; fi
done <<'EOF'
ok|feat/emmc-of-the-cm5|feat(rpi5): eMMC of the CM5
ok|feature/rpi4-devicetree|fix!: a device tree for the CM4
ok|dependabot/github_actions/actions/checkout-7.0.2|ci: bump actions/checkout from 7.0.1 to 7.0.2
no|Feat/EMMC|feat: eMMC
no|emmc|feat: eMMC
no|feat/emmc|Added the eMMC
no|feat/emmc|feat:eMMC
no|feat/emmc|feat: the eMMC of the Compute Module 5, also of the CM5 Lite, on every carrier
EOF

memory_limit_off() { load_board rpi4; [[ " $SETTINGS " == *" RamLimitTo3GB=0 "* ]]; }
check "rpi4: the memory limit of 3 GB is off" memory_limit_off
cm5_device_trees() {
  local dtb
  load_board rpi5
  for dtb in bcm2712-rpi-cm5-cm5io bcm2712-rpi-cm5-cm4io bcm2712-rpi-cm5l-cm5io bcm2712-rpi-cm5l-cm4io; do
    [[ " $DTB_FILES " == *" $dtb.dtb "* ]] || return 1
  done
}
check "rpi5: the device trees of the Compute Module 5" cm5_device_trees
emmc_patch() { grep -q 'case 0x18: // CM5' "$1" && grep -q 'case 0x1a: // CM5 Lite' "$1"; }
check "rpi5: the patch for the eMMC knows the CM5 and the CM5 Lite" emmc_patch builder/patches/pi5/0002-emmc-of-the-compute-module-5.patch
acpi_by_default() { load_board rpi4; [[ " $SETTINGS " == *" SystemTableMode=0 "* ]]; }
check "rpi4: ACPI by default" acpi_by_default
device_tree_option() {
  load_board rpi4; device_tree_only
  [[ " $SETTINGS " == *" SystemTableMode=2 "* && " $SETTINGS " == *" RamLimitTo3GB=0 "* && $SETTINGS != *SystemTableMode=0* ]]
}
check "rpi4 devicetree: a device tree and all memory" device_tree_option
check "refuses devicetree on a board without SystemTableMode" refuses build rpi3 devicetree
fixed_tools() { ! grep -vE '^(#|$)' scripts/tools.txt | awk '$2 !~ /^v?[0-9]+\.[0-9.]+$/' | grep .; }
check "every tool has a fixed version" fixed_tools
# shellcheck disable=SC2016  # the text of the file
check "the devcontainer uses the registry of .env" grep -qF '${REGISTRY_DHI_IO:-dhi.io}/${DEVCONTAINER_BASE' compose.yaml

# docs/use-cases.md: every use case names a test that exists, and a decision that exists
use_cases_have() { awk -v "want=$1" '/^## UC-/ { if (name && !n) { print "      " name; bad = 1 } name = $0; n = 0 } $0 ~ want { n++ }
  END { if (!n) print "      " name; exit bad || !n }' docs/use-cases.md; }
named_tests_exist() {
  local line file text bad=0 named='^- .(tests/[^ ]+).: "(.+)"$'
  while IFS= read -r line; do
    file='' text=''
    if [[ $line =~ $named ]]; then file=${BASH_REMATCH[1]} text=${BASH_REMATCH[2]}; fi
    if [ ! -f "$file" ] || ! grep -qF -- "$text" "$file"; then echo "      $line"; bad=1; fi
  done < <(grep '^- .tests/' docs/use-cases.md)
  return "$bad"
}
decisions_exist() {
  local adr bad=0
  while IFS= read -r adr; do
    grep -q "^## $adr: " docs/decisions.md || { echo "      $adr"; bad=1; }
  done < <(grep -ohE 'ADR-[0-9]+' docs/*.md AGENTS.md | sort -u)
  return "$bad"
}
check "every use case names a test" use_cases_have '^- .tests/'
check "every use case names a decision" use_cases_have 'Design: ADR-'
check "the tests in docs/use-cases.md exist" named_tests_exist
check "the decisions in the documentation exist" decisions_exist
check "the architecture is valid and its pages are up to date" python3 docs/tooling/check_calm.py docs
exit $failed

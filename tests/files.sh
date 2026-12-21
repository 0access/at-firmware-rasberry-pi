#!/usr/bin/env bash
# Check the files of a build, without starting it.
#
#   tests/files.sh <board> [release|debug][-secure-boot][-signed-boot][-tpm][-devicetree]
# shellcheck source=../scripts/lib.sh
. "$(dirname "$0")/../scripts/lib.sh"
[ $# -ge 1 ] || usage 1
load_board "$1"
OUT=build/$BOARD/${2:-release}
content=files; [[ $OUT != *-signed-boot* ]] || content=signed
[ -f "$OUT/firmware.json" ] || die "$OUT: no build (scripts/firmware.sh build $BOARD ${2:-release})"

config() { sed -n "s/^$1=//p" "$OUT/files/config.txt"; }
size() { wc -c < "$1" | tr -d ' '; }
start=$(config device_tree_address) end=$(config device_tree_end)

if [[ $OUT == *-tpm ]]; then
  BOOT_FILES+=" $TPM_OVERLAY"
  grep -qx "dtoverlay=$(basename "$TPM_OVERLAY" .dtbo)" "$OUT/files/config.txt" || die "config.txt does not load $TPM_OVERLAY"
fi
if [ -n "$DEVICE_TREE_OVERLAY" ]; then
  BOOT_FILES+=" overlays/$DEVICE_TREE_OVERLAY.dtbo licences/$DEVICE_TREE_OVERLAY.txt"
  grep -qx "dtoverlay=$DEVICE_TREE_OVERLAY" "$OUT/files/config.txt" || die "config.txt does not load $DEVICE_TREE_OVERLAY"
fi
read -ra files <<< "$BOOT_FILES $DTB_FILES RPI_EFI.fd config.txt LICENCE.broadcom COPYING.linux"
for name in README LICENSE edk2 openssl libfdt tf-a; do files+=("licences/$name.txt"); done
[ "$SOURCES" != MAINLINE ] || files+=(licences/libtl.txt)
for file in "${files[@]}"; do [ -s "$OUT/files/$file" ] || die "$file is missing or empty"; done
ok "all ${#files[@]} files are there"

# The firmware is loaded at address 0 and the device tree after it: they must not overlap
fd=$(size "$OUT/files/RPI_EFI.fd")
(( fd <= start )) || die "RPI_EFI.fd is $fd bytes, but the device tree is at $start"
ok "RPI_EFI.fd ends before the device tree starts ($start)"
for file in "$OUT"/files/*.dtb; do
  [ "$(od -An -tx1 -N4 "$file" | tr -d ' ')" = d00dfeed ] || die "$file is not a device tree"
  (( $(size "$file") <= end - start )) || die "$file does not fit between $start and $end"
done
ok "every device tree is valid and fits"

zip=$(sed -n 's/^  "zip": "\(.*\)",$/\1/p' "$OUT/firmware.json")
grep -q "\"zip\": \"$(sha256 "$OUT/$zip" | cut -d' ' -f1)\"" "$OUT/firmware.json" || die "$zip: checksum is not the one in firmware.json"
[ "$(unzip -Z1 "$OUT/$zip" | grep -vc '/$')" = "$(find "$OUT/$content" -type f | wc -l | tr -d ' ')" ] || die "$zip does not have all files"
ok "$zip is complete"

if [[ $OUT == *-secure-boot* ]]; then
  test_image
  vars=$(docker run --rm -i --network none "$TEST_IMAGE" sh -c 'cat > /fd; virt-fw-vars -i /fd --print 2>/dev/null' < "$OUT/files/RPI_EFI.fd")
  for name in PK KEK db SecureBootEnable; do grep -qE "^$name +" <<< "$vars" || die "$name is not in the settings of RPI_EFI.fd"; done
  ok "the keys are in RPI_EFI.fd and Secure Boot is on"
  certs=$(mktemp -d)
  secure_boot_certs "$certs"
  fingerprints() { sort -u | tr -d '\r'; }
  # one line per certificate: PK, KEK or db, and its fingerprint
  want=$(for cert in "$certs"/*.crt; do name=${cert##*/}; echo "${name%%-*} $(openssl x509 -in "$cert" -noout -fingerprint -sha256 | sed 's/.*=//')"; done | fingerprints)
  found=$(docker run --rm -i --network none "$TEST_IMAGE" sh -c 'cd "$(mktemp -d)"; cat > fd; virt-fw-vars -i fd --extract-certs >/dev/null 2>&1
    for cert in *.pem; do echo "${cert%%-*} $(openssl x509 -in "$cert" -noout -fingerprint -sha256 | sed "s/.*=//")"; done' < "$OUT/files/RPI_EFI.fd" | fingerprints)
  rm -rf "$certs"
  [ "$want" = "$found" ] || die "RPI_EFI.fd does not have the certificates of SECURE_BOOT_PK, SECURE_BOOT_KEK and SECURE_BOOT_DB"
  ok "they are the certificates of the settings"
fi
if [ $content = signed ]; then
  signature=$(mktemp)
  sed -n 's/^rsa2048: //p' "$OUT/signed/boot.sig" | xxd -r -p > "$signature"
  openssl dgst -sha256 -verify "$OUT/boot.pub" -signature "$signature" "$OUT/signed/boot.img" >/dev/null || die "boot.sig is not valid"
  rm -f "$signature"
  ok "boot.img has a valid signature"
fi

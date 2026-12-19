#!/bin/bash
# Secure the files for the boot partition in /files:
#   SECURE_BOOT=1  put the certificates of /certs in the settings of the firmware, and turn Secure Boot on
#   SIGNED_BOOT=1  also make /signed/boot.img, with all files in it; scripts/firmware.sh signs it
set -euo pipefail
mkdir -p /signed
if [ "$SECURE_BOOT" = 1 ]; then
  owner=5b1f2e0c-7d64-4c0b-9a53-0c3e6b7a2f41   # any GUID: it only tells who added the keys
  args=()
  for cert in /certs/PK-*.crt; do args+=(--set-pk "$owner" "$cert"); done
  for cert in /certs/KEK-*.crt; do args+=(--add-kek "$owner" "$cert"); done
  for cert in /certs/db-*.crt; do args+=(--add-db "$owner" "$cert"); done
  virt-fw-vars --inplace /files/RPI_EFI.fd --secure-boot "${args[@]}"
fi
if [ "$SIGNED_BOOT" = 1 ]; then
  size=$(( $(du -sk /files | cut -f1) + 4096 ))
  truncate -s "${size}K" /signed/boot.img
  mformat -i /signed/boot.img -v BOOT -T $(( size * 2 )) -h 64 -s 32 ::
  mcopy -i /signed/boot.img -s /files/* ::
  printf 'boot_ramdisk=1\n' > /signed/config.txt
fi

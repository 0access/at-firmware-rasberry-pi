#!/bin/bash
# Collect the files of Raspberry Pi for the boot partition, with their licences, into /out.
# /linux-sources gets the commits of Linux that the device trees were made from: they are GPL, so people can ask for the source.
set -euo pipefail
# collect <repository@commit> <file>...
collect() {
  local source=$1 dir file; shift
  dir=$(mktemp -d)
  fetch "$dir" "$source" "${@/#/boot/}" extra/git_hash
  for file in "$@"; do install -D -m 0644 "$dir/boot/$file" "/out/$file"; done
  echo "https://github.com/raspberrypi/linux/tree/$(cat "$dir/extra/git_hash")" >> /linux-sources
}
read -ra boot <<< "$BOOT_FILES"
read -ra dtb <<< "$DTB_FILES"
collect "$BOOT_SOURCE" "${boot[@]}" LICENCE.broadcom COPYING.linux
collect "$DTB_SOURCE" "${dtb[@]}"

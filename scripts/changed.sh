#!/usr/bin/env bash
# Print "true" when the firmware can be another one than in the last release, and "false" when only other files changed, such as
# the documentation. GitHub Actions then builds nothing, and the last release stays the newest (docs/versions.md).
#
#   scripts/changed.sh
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

# everything that goes into the firmware, or chooses which zip files there are
INPUTS=(boards builder versions.env LICENSE scripts/firmware.sh scripts/lib.sh .github/workflows/build.yml)
# as "year month index tag", to sort them; the older tags are yyyymm-index
last=$(git tag --merged HEAD | sed -nE -e 's/^([0-9]{4})\.([1-9]|1[0-2])\.(0|[1-9][0-9]*)$/\1 \2 \3 &/p' \
  -e 's/^([0-9]{4})([0-9]{2})[.-](0|[1-9][0-9]*)$/\1 \2 \3 &/p' | sort -k 1,1n -k 2,2n -k 3,3n | tail -n 1 | cut -d ' ' -f 4)
if [ -n "$last" ] && git diff --quiet "$last" HEAD -- "${INPUTS[@]}"; then echo false; else echo true; fi

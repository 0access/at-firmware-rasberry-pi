#!/usr/bin/env bash
# Print "true" when the firmware can be another one than in the last release, and "false" when only other files changed, such as
# the documentation. GitHub Actions then builds nothing, and the last release stays the newest (docs/versions.md).
#
#   scripts/changed.sh
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

# everything that goes into the firmware, or chooses which zip files there are
INPUTS=(boards builder versions.env LICENSE scripts/firmware.sh scripts/lib.sh .github/workflows/build.yml)
# as "month index tag", to sort them; the older tags have a - in place of the point
last=$(git tag --merged HEAD | sed -nE 's/^([0-9]{6})[.-](0|[1-9][0-9]*)$/\1 \2 &/p' | sort -k 1,1n -k 2,2n | tail -n 1 | cut -d ' ' -f 3)
if [ -n "$last" ] && git diff --quiet "$last" HEAD -- "${INPUTS[@]}"; then echo false; else echo true; fi

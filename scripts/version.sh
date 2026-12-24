#!/usr/bin/env bash
# Print the version of the next release: yyyy.mm.index, such as 2026.12.0. The index starts at 0 in every month (UTC), and is one
# higher than the highest tag of that month. It only prints: GitHub Actions makes the tag, after the tests (docs/versions.md).
# The month has no leading zero (2027.1.0), so that it is also SemVer. Tags in the old form, 202612-6, count for their month.
#
#   scripts/version.sh [yyyy.mm]    default: this month
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

month=${1:-$(date -u +%Y.%m)}
month=${month/.0/.} year=${month%%.*}
[[ $month =~ ^[0-9]{4}\.([1-9]|1[0-2])$ ]] || usage
old=$year$(printf %02d "${month#*.}")
last=$(git tag --list | sed -nE "s/^($year\.${month#*.}\.|${old}[.-])(0|[1-9][0-9]*)$/\2/p" | sort -n | tail -n 1)
echo "$month.$((${last:--1} + 1))"

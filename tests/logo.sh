#!/usr/bin/env bash
# Test the check of the custom boot logo, in a container. Takes seconds; does not build firmware.
# shellcheck source=../scripts/lib.sh
. "$(dirname "$0")/../scripts/lib.sh"
require docker

# a logo that cannot be used stops the build, and the files of an earlier build stay
copy=$(mktemp -d)
trap 'rm -rf "$copy"' EXIT
cp -R scripts boards builder LICENSE versions.env .env.example .dockerignore "$copy/"
mkdir -p "$copy/build/rpi3/release"
touch "$copy/build/rpi3/release/earlier"
echo 'not an image' > "$copy/logo.png"
if log=$(CUSTOM_BOOT_LOGO=logo.png VERSION=test "$copy/scripts/firmware.sh" build rpi3 2>&1); then die "a wrong logo does not stop the build"; fi
grep -q 'CUSTOM_BOOT_LOGO: cannot read the image' <<< "$log" || die "the reason is not shown: $log"
[ -f "$copy/build/rpi3/release/earlier" ] || die "the earlier build is gone"
ok "a wrong logo stops the build with the reason"

# the same image as firmware.sh uses; it was just made
docker run --rm -i --network none --entrypoint python3 at-firmware-raspberry-pi-logo - < tests/logo-inside.py

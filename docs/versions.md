# Versions

`versions.env` pins every source to a commit, so a build always uses the same code. `firmware.json`, next to each build,
lists what went into it.

## Update

1. Change the commits in `versions.env`:
   - `MAINLINE_EDK2`: a [stable release](https://github.com/tianocore/edk2/releases) of EDK2.
   - `MAINLINE_PLATFORMS` and `MAINLINE_NON_OSI`: these have no releases. Use the commits that
     [pftf/RPi4](https://github.com/pftf/RPi4) uses with that EDK2 release.
   - `PI5_*`: take all of them from one commit of [NumberOneGit/rpi5-uefi](https://github.com/NumberOneGit/rpi5-uefi).
     Check that `TFA_FLAGS` in `boards/rpi5/board.env` still has the flags of its `build.sh`. When its master has the fix for the eMMC
     of the CM5, remove `builder/patches/pi5/0002-emmc-of-the-compute-module-5.patch` (ADR-18).
   - `RPI_FIRMWARE`: a [release](https://github.com/raspberrypi/firmware/tags) of the Raspberry Pi firmware.
   - When the build says "no place for ML-DSA", EDK2 changed the OpenSSL library that `builder/ml-dsa.py` adds it to. Look whether the
     new version has ML-DSA and the curves in it already, and change or remove that step.
2. Run `tests/unit.sh`, and build and test every board.
3. Test it on the hardware, at least on the Raspberry Pi 5.

The tools of the devcontainer and GitHub Actions are in `scripts/tools.txt`. Change a version there, and run
`scripts/tools.sh checksums`.

## Release

Merge to `main`. GitHub Actions builds and tests all boards, the Raspberry Pi 4 also with `devicetree`, and the 4 and 5 with `tpm`, then tags the commit and
puts the zip files in a GitHub release. When a build or a test fails, there is no tag and no release.

The version is `yyyy.mm.index`, such as `2027.1.0`: the year and month (UTC), and an index that starts at 0 in every month.
The month has no leading zero (`2027.1.0`), so every version is also SemVer. The firmware shows it as its version.
`scripts/version.sh` prints the next one, from the tags that your clone has.

- Only a change of the firmware is a release (ADR-20). After a merge of only documentation or tests, the last release stays the newest:
  `scripts/changed.sh` tells which one it is.
- The files of a release are the ones that were tested. They are never built again: use the same zip everywhere.
- `main` only takes reviewed pull requests whose builds and tests passed, as one squashed commit: see
  [CONTRIBUTING.md](../CONTRIBUTING.md#rules-of-main). Only GitHub Actions makes the tags of a release, and nobody can move them.
- The rules are in `.github/rulesets`. Put them on GitHub once: Settings > Rules > Rulesets > New ruleset > Import a ruleset, one
  per file. When a build is added to or removed from the workflow, change `protect-main.json` and import it again: `tests/unit.sh`
  fails until both agree.
- Releases are made one at a time. When more merges wait, GitHub only builds the last one, and that release has all of them.
- There are no builds with `secure-boot` or `signed-boot`: GitHub has no keys. Build those yourself. The builds with `tpm` need no keys.

Updating can change which code is in the firmware. Check the table in [Licences](licences.md) after it.

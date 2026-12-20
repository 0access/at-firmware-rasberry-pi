# Versions

`versions.env` pins every source to a commit, so a build always uses the same code. `firmware.json`, next to each build,
lists what went into it.

## Update

1. Change the commits in `versions.env`:
   - `MAINLINE_EDK2`: a [stable release](https://github.com/tianocore/edk2/releases) of EDK2.
   - `MAINLINE_PLATFORMS` and `MAINLINE_NON_OSI`: these have no releases. Use the commits that
     [pftf/RPi4](https://github.com/pftf/RPi4) uses with that EDK2 release.
   - `PI5_*`: take all of them from one commit of [NumberOneGit/rpi5-uefi](https://github.com/NumberOneGit/rpi5-uefi).
     Check that `TFA_FLAGS` in `boards/rpi5/board.env` still has the flags of its `build.sh`.
   - `RPI_FIRMWARE`: a [release](https://github.com/raspberrypi/firmware/tags) of the Raspberry Pi firmware.
   - When the build says "no place for ML-DSA", EDK2 changed the OpenSSL library that `builder/ml-dsa.py` adds it to. Look whether the
     new version has ML-DSA and the curves in it already, and change or remove that step.
2. Run `tests/unit.sh`, and build and test every board.
3. Test it on the hardware, at least on the Raspberry Pi 5.

The tools of the devcontainer and GitHub Actions are in `scripts/tools.txt`. Change a version there, and run
`scripts/tools.sh checksums`.

## Release

Push a tag that starts with `v`. GitHub Actions builds all boards and puts the zip files in a GitHub release. The
firmware shows the tag as its version.

Updating can change which code is in the firmware. Check the table in [Licences](licences.md) after it.

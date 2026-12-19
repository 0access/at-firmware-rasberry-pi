# CLAUDE.md

Builds UEFI firmware (EDK2) for the Raspberry Pi 3, 4 and 5, made for network boot. README.md has the layout, docs/ the details.

## Commands

```sh
scripts/firmware.sh build <rpi3|rpi4|rpi5> [debug] [secure-boot] [signed-boot] [tpm]   # needs Docker
tests/files.sh <board> [release|debug][-secure-boot][-signed-boot][-tpm]               # check that build
tests/unit.sh                                                                         # takes a second, no Docker
task validate                                                                         # linters; scripts/tools.txt has their versions
scripts/firmware.sh build-emulator     # first, for the next three
tests/netboot.sh; tests/secureboot.sh; tests/tpm.sh
tests/boot.sh                          # starts the rpi3 release build; a debug build stops at an assertion in the emulator
```

Run `tests/unit.sh` and the linters after every change, and the test of the part that you changed. GitHub Actions runs all of them.

## How it fits together

- `versions.env` pins every source to a commit. The Raspberry Pi 3 and 4 use mainline EDK2 (`MAINLINE_*`), the 5 a community port
  with an older EDK2 (`PI5_*`). Code in `builder/` has to compile with both, unless only one board uses it.
- `scripts/firmware.sh` reads `boards/<board>/board.env` and passes it to `builder/Dockerfile` as build arguments. The steps in
  there are the scripts in `builder/`.
- Changes to EDK2 are patches in `builder/patches` (`all` for every board, `mainline` for the 3 and 4), or edits by `builder/configure.py` and
  `builder/tpm.py`. Both must fail when the text they look for is gone, not skip it.
- Our own drivers: `builder/network` (Ethernet of the 3 and 5) and `builder/tpm`.

## Rules

- **Say what is tested.** The emulator does not have the hardware around the drivers: clocks, pins, PHY. Never write that
  something works on a board when it only ran in an emulator.
- **No GPL code in the firmware.** Linux and U-Boot are only for facts about the hardware. New source files start with
  `SPDX-License-Identifier: BSD-2-Clause-Patent`. When other code gets into the firmware, update `builder/licences.sh` and
  docs/licences.md.
- **No keys in Git or in an image.** They are in `keys/`. Signing happens outside the container.
- The same files have to work on every board of a type: no MAC address or serial number in saved settings (docs/netboot.md).
- Scripts run on Linux and on macOS: no GNU-only options in `scripts/` and `tests/*.sh`, and nothing newer than Bash 3.2. What runs
  in a container (`builder/`, `tests/*-inside.sh`) can use both.
- Keep it simple: short scripts, comments only for what the code cannot tell, plain English in the docs.
- Update the docs in the same change.

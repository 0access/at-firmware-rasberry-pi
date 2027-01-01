# Decisions

The choices behind this project (architecture decision records, ADR): why it is like this, and what else was possible. The
[use cases](use-cases.md) have the requirements.

Follow these in every change. To choose something else, add a new ADR at the end, and write "Replaced by ADR-n" at the status of the
old one. Do not rewrite an old one, so that the reason stays known. All are accepted unless the status says otherwise.

## ADR-1: Build EDK2 from source, with mainline where possible

Status: accepted

- **Why:** ready-made firmware cannot have our settings, keys, drivers and patches in it.
- **Choice:** the Raspberry Pi 3 and 4 use mainline EDK2. The 5 uses a community port, because mainline does not support it.
- **Other options:** the zip files of pftf (no own keys or drivers); one community version for all boards (older, less maintained).
- **Result:** two versions of EDK2. Code in `builder/` has to compile with both. The Raspberry Pi 5 stays experimental.

## ADR-2: Pin every source, and build in a container

Status: accepted

- **Why:** the same commit has to give the same firmware, on a Mac, on Linux and in GitHub Actions.
- **Choice:** `versions.env` has a commit or digest for everything. Docker compiles. Docker and a shell are all that you need.
- **Other options:** following branches (a build can change by itself); tools on the computer (differs per computer).
- **Result:** updates are done by hand: [Versions](versions.md).

## ADR-3: A board is a folder, and changes to EDK2 are patches that can fail

Status: accepted

- **Why:** new boards and new versions of EDK2 have to be easy, and a change that silently does nothing is dangerous.
- **Choice:** `boards/<name>/` has everything of one board. Changes are small patches, or scripts that look for a text. They stop the build
  when that text is gone.
- **Other options:** a fork of EDK2 (must be merged again for every version).
- **Result:** an update can stop the build. That is on purpose.

## ADR-4: Find the boot options on every start

Status: accepted

- **Why:** over TFTP the firmware cannot save settings, and saved boot options have the MAC address of one board.
- **Choice:** our patch finds all devices on every start, replaces the boot options of another board, and keeps trying.
- **Other options:** one file per board (a lot of work for many machines); settings on the TFTP server (UEFI cannot write there safely).
- **Result:** one set of files for all boards of a type. Changes in the setup screen are lost without an SD card.

## ADR-5: Settings are in Git, not on the screen

Status: accepted

- **Why:** follows from ADR-4. The standard 3 GB limit of the Raspberry Pi 4 also came back with every start.
- **Choice:** `SETTINGS` in `board.env` changes the defaults at build time. The 3 GB limit is off.
- **Result:** another setting needs a new build. Very old systems need `RamLimitTo3GB=1`.

## ADR-6: Write our own Ethernet drivers for the Raspberry Pi 3 and 5

Status: accepted, not tested on hardware

- **Why:** EDK2 has no driver for these ports, and network boot is the main use case.
- **Choice:** small drivers in `builder/network`, under the licence of EDK2. Linux is only read for facts about the hardware.
- **Other options:** only USB adapters (an extra part per board, and not all work); porting the Linux driver (GPL, see ADR-12).
- **Result:** we maintain them. Emulated chips test them, so a test on a real board is still needed.

## ADR-7: Secure Boot and signed boot are two separate options

Status: accepted

- **Why:** they protect different steps, and not every board has both. A mistake can lock a board for ever.
- **Choice:** both are off by default. Only your own keys are trusted, not those of Microsoft. Signing happens outside the build
  container, and private keys never go in Git, an image or the firmware.
- **Other options:** one option for both (the Raspberry Pi 3 cannot do signed boot); keys of Microsoft by default (too many people can
  then sign).
- **Result:** nothing here writes a key in the chip. The owner does that, after a warning.

## ADR-8: Post-quantum only for the CA, with ML-DSA-87

Status: accepted

- **Why:** a root CA lives for many years. EDK2 only has ML-DSA-87, and the tools cannot sign programs with ML-DSA.
- **Choice:** an ML-DSA-87 root or intermediate CA is allowed, with an RSA or ECDSA certificate below it for the programs.
- **Other options:** ML-DSA-44 and 65 (EDK2 does not know them); waiting (then the root has to be replaced later).
- **Result:** the Raspberry Pi 5 needs a change to its older EDK2. The documentation says that the boot itself is not quantum-safe.

## ADR-9: ECDSA with the small OpenSSL library of EDK2

Status: accepted

- **Why:** the OpenSSL that the boards use by default has no elliptic curves. The complete one is 124 KB too large for the debug build
  of the Raspberry Pi 3 with a TPM.
- **Choice:** `OpensslLibFullLite` for mainline, to which `builder/ml-dsa.py` adds ML-DSA. The older EDK2 of the Raspberry Pi 5 does not have it and uses
  `OpensslLibFull`; that board has room. Only P-256, P-384 and P-521.
- **Other options:** the complete library everywhere (does not fit); fewer features on the Raspberry Pi 3.
- **Result:** two libraries to check when EDK2 is updated. RSA keeps working, and stays the default of `keys.sh create`.

## ADR-10: Do not support revoking a certificate

Status: accepted

- **Why:** UEFI does not look at dates, and a list of revoked certificates (`dbx`) must be updated on every board.
- **Choice:** to stop an old certificate, trust another CA and build again. `keys.sh sign` refuses what the firmware would refuse.
- **Result:** use a CA that only signs software.

## ADR-11: The TPM is an option of the build, at one fixed place

Status: accepted, not tested on hardware

- **Why:** the Compute Blade and most modules have the TPM on SPI bus 0, chip select 1. Other boards can use those pins for something else.
- **Choice:** the option `tpm`, with our own drivers for the SPI controllers. Without a TPM the firmware starts as usual.
- **Other options:** always on (takes the pins); looking for it on all pins (can disturb other hardware).
- **Result:** another build per choice. The system gets a device tree, because Linux only finds the TPM that way.

## ADR-12: Open source under BSD-2-Clause-Patent, without GPL code in the firmware

Status: accepted

- **Why:** everyone has to be able to use it and contribute, and the licence has to fit EDK2, OpenSSL and TF-A.
- **Choice:** the licence of EDK2 itself. Files that are not open source or are GPL stay separate files in the zip.
- **Other options:** GPL (cannot go back into EDK2); MIT (says nothing about patents).
- **Result:** drivers cannot be copied from Linux or U-Boot. `licences/` in every zip has the texts.

## ADR-13: Test in emulators, and say what that does not show

Status: accepted

- **Why:** there is no board in GitHub Actions, and firmware that does not start is hard to repair.
- **Choice:** QEMU with the real boot manager and drivers, simulated chips where QEMU has none, and fixed tool versions.
- **Other options:** only checking that it compiles; boards in a lab (not there yet).
- **Result:** the documentation names what is not tested, and asks for tests on hardware.

## ADR-14: The architecture is a CALM model, and the pages are made from it

Status: accepted

- **Why:** drawings made by hand are soon wrong, and nothing can check them.
- **Choice:** one model in FINOS CALM in `docs/calm`, checked by its schemas. `docs/tooling` makes the pages, the same way in every
  repository. They are in Git, so that everybody can read them on GitHub.
- **Other options:** only Mermaid in Markdown (nothing checks that the diagrams agree with each other); pages that are only made in
  GitHub Actions (not there when you read the repository).
- **Result:** a change of a part, connection or flow also changes the model. Making the pages needs Docker.

## ADR-15: Every merge to main is a release, with the version yyyy.mm.index

Status: accepted. Changed by ADR-20: only a merge that changes the firmware.

- **Why:** a release by hand is forgotten, and the firmware on a board has to show from which code it was made.
- **Choice:** GitHub Actions chooses the version before the build, because it is in the firmware. It makes the tag only after all tests.
  The index starts at 0 in every month. The month has no leading zero (`2027.1.0`), so every version is also SemVer.
  The tags up to `202612-6` have the older form `yyyymm-index`. They stay, and count: the next one is `2026.12.7`.
- **Other options:** a tag `v*` made by hand (how it was before); semantic versions (somebody has to choose the number, and there is no
  API that it says something about).
- **Result:** a tag always has tested files. A change of only the documentation is a release too. Runs on `main` wait for each other.

## ADR-16: A device tree is an option of the Raspberry Pi 4 build, ACPI stays the default

Status: accepted

- **Why:** with ACPI, Linux does not see all hardware of the Raspberry Pi 4. On a Compute Module 4 the USB 2.0 controller is missing,
  so Talos finds no USB disk. The setting cannot be changed on the screen of a board that starts from the network (ADR-5).
- **Choice:** the option `devicetree` sets `SystemTableMode=2`. Releases have a second zip of the Raspberry Pi 4 with it.
- **Other options:** a device tree by default: systems that need ACPI, such as Windows and ESXi, would stop working; both (`1`): Linux
  then takes the device tree, so it changes the same for every Linux; a board folder of its own: a copy of all files of the board.
- **Result:** one more build in every release. The Raspberry Pi 5 is not changed: it always has a device tree.

## ADR-17: Describe the RP1 chip a second time, for the standard Linux kernel

Status: accepted, not tested on hardware

- **Why:** Talos and Kairos use the standard kernel. It does not understand how the device tree of Raspberry Pi describes the RP1
  chip, so it finds no Ethernet port on a Raspberry Pi 5 or CM5.
- **Choice:** an overlay (`builder/devicetree/rp1-nexus.dts`) adds the description of the standard kernel next to that of Raspberry
  Pi, and the firmware fills in the MAC address and the PHY of the board when it starts. Each kernel ignores the other description.
  It has the SPI bus of the TPM too, which only the option `tpm` turns on (ADR-11).
- **Other options:** replacing the description of Raspberry Pi (their kernel stops working); a zip per system (twice the files, and
  the user has to choose); ACPI (Linux has no ACPI driver for the RP1 chip).
- **Result:** the overlay is MIT, from Linux, and a separate file in the zip (ADR-12). A change of the device trees of Raspberry Pi
  can break it: `tests/device-tree.sh` checks every device tree of the board.

## ADR-18: The eMMC of the CM5 with a patch from the emmc branch of the port

Status: accepted, not tested on hardware

- **Why:** without the eMMC, a CM5 can only start a system from NVMe, USB or the network. The port that we use (ADR-1) has a fix in its
  `emmc` branch, but not in the version that we pin.
- **Choice:** that fix as our patch `builder/patches/pi5/0002-emmc-of-the-compute-module-5.patch`, on the sources of `versions.env`.
  It keeps the line that turns on the power of the WiFi, which the fix removes.
- **Other options:** pinning the `emmc` branch (its EDK2 commit is not on GitHub, and it misses newer changes of master); a driver of our
  own (much work, for a controller that EDK2 already has a driver for); waiting.
- **Result:** remove the patch when the port has the fix in master. Until then an update of `PI5_PLATFORMS` can stop the build (ADR-3).

## ADR-19: Rulesets in Git protect main, and a workflow checks the names

Status: accepted

- **Why:** every change to `main` is a release (ADR-15), so it has to be reviewed and tested, and its name has to say what it is.
- **Choice:** rulesets of GitHub, kept in `.github/rulesets` so that they are reviewed like code. `main`: a pull request, one review,
  all checks, an up-to-date branch, squash merges only, linear history and signed commits; admins may skip the review. Release tags:
  only GitHub Actions makes them. Names follow Conventional Commits, checked by `tests/names.sh` in a workflow of its own.
- **Other options:** classic branch protection (one per branch, not in a file); naming rules in the ruleset itself (not certain to
  work on every GitHub plan); merge commits (a release would not be one commit).
- **Result:** the files have to be imported by hand after a change. A new build in the workflow is also a new required check.

## ADR-20: Build once, and release the files that were tested

Status: accepted

- **Why:** a release has to be the firmware that was tested. A merge of only the documentation built all firmware again, as a new
  release. Somebody who tested a release on a board then had to test the next one, although nothing had changed.
- **Choice:** a merge builds the firmware once, tests those files, and the release has the same files: the release job builds nothing.
  When nothing that goes into the firmware changed since the last release (`scripts/changed.sh`), there is no build and no release. To
  use a release in another place, take the same zip: `firmware.json` has its checksum.
- **Other options:** the files of the pull request as the release (their version is not known yet, and it is in the firmware);
  a release for every merge, with the old files (the version in the firmware is then not that of the release).
- **Result:** the version of a release can be older than the last merge. A new list of files that go into the firmware also has to be
  in `scripts/changed.sh`. The emulator tests use firmware of their own, built from the same sources (ADR-13).
  
## ADR-21: The boot order is a list per board, with the network first

Status: accepted

- **Why:** network boot is the main use case, and the server has to decide what a machine starts. EDK2 puts disks first, and an installed
  system puts itself before everything else, so a machine with a system on its NVMe disk never asked the network again.
- **Choice:** `BOOT_ORDER_<BOARD>` in `.env` lists the kinds of devices per board, by default the network first on every board. Our patch
  `builder/patches/all/0002-boot-order-of-the-board.patch` sorts `BootOrder` like that on every start, with the list as a fixed value.
- **Other options:** always the network first (no choice for machines that have to start without a server); a setting that is saved (the
  saved one would win from a new build); only sorting when there are no saved settings (an installed system still goes first).
- **Result:** another order needs a new build, as in ADR-5. It is in `.env` and not in `board.env`, because it depends on where
  the board is used and not on the hardware; the releases use `.env.example`. With the network first, the server must not offer an installer to a machine
  that is already installed, and without a server the start takes longer.

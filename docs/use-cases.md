# Use cases

What this project is for. Every use case has the requirement, how to use it, and the tests that show it works. Start here for
every change: a new feature is a new use case with a test, and [Decisions](decisions.md) has the reasons behind the design.

`tests/unit.sh` checks that every use case names a test and that this test exists. The text between quotes is what the test prints.

**No use case has been tested on a real Raspberry Pi yet.** The tests use files and emulators. "Not tested" says what that leaves open.

## UC-1: UEFI firmware for the Raspberry Pi 3, 4 and 5

I can build firmware with which a Raspberry Pi 3, 4 or 5 starts a standard arm64 system, the way a PC does.

How: `scripts/firmware.sh build <board>`, see [Boards](boards.md). Design: ADR-1, ADR-2, ADR-3.

- `tests/unit.sh`: "every board folder is a board"
- `tests/files.sh`: "every device tree is valid and fits"
- `tests/files.sh`: "RPI_EFI.fd ends before the device tree starts"
- `tests/boot.sh`: "rpi3: UEFI starts, up to the boot prompt"

Not tested: starting a Raspberry Pi 4 or 5 build. QEMU cannot do that.

## UC-2: Start from the network without storage

A Raspberry Pi without an SD card loads the firmware from a TFTP server and starts a system from the network. Nobody has to press a
key, and it keeps trying when the network comes later.

How: [Network boot](netboot.md). Design: ADR-4.

- `tests/netboot-inside.sh`: "$name: started from the network"
- `tests/netboot-inside.sh`: "machine late-adapter"

Not tested: the step before UEFI, where the Raspberry Pi itself loads the files with TFTP.

## UC-3: The same files for every Raspberry Pi of a type

I can copy the firmware to another board. It is not bound to the MAC address of the first one
([issue 59](https://github.com/pftf/RPi4/issues/59), [issue 131](https://github.com/pftf/RPi4/issues/131)).

How: nothing to do. Settings go in `boards/<name>/board.env`. Design: ADR-4, ADR-5.

- `tests/netboot-inside.sh`: "board-a: its boot options contain its MAC address"
- `tests/netboot-inside.sh`: "board-b: only its own boot options are left"
- `tests/unit.sh`: "$board: settings"

## UC-4: Use all memory of a Raspberry Pi 4

The firmware does not stop at 3 GB.

How: it is the default; `RamLimitTo3GB` in `boards/rpi4/board.env`. Design: ADR-5.

- `tests/unit.sh`: "rpi4: the memory limit of 3 GB is off"

Not tested: how much memory a system sees on a board.

## UC-5: Use the built-in Ethernet port of every board

Network boot works with the port of the Raspberry Pi 3 and 5 too, for which EDK2 has no driver.

How: nothing to do. [Network boot](netboot.md#network-adapters) has the adapters. Design: ADR-6.

- `tests/netboot-inside.sh`: "machine pi-3b "
- `tests/netboot-inside.sh`: "machine pi-3b-plus"
- `tests/netboot-inside.sh`: "machine pi-5"
- `tests/unit.sh`: "$board: network driver"

Not tested: the chips themselves, and the clocks, pins, reset and PHY around them.

## UC-6: Only start software that I signed (Secure Boot)

The firmware refuses an EFI program without a signature of my keys.

How: `scripts/keys.sh create`, and build with `secure-boot`: [Secure Boot](secure-boot.md). Design: ADR-7.

- `tests/secureboot-inside.sh`: "unsigned:refused"
- `tests/secureboot-inside.sh`: "stranger:refused"
- `tests/files.sh`: "the keys are in RPI_EFI.fd and Secure Boot is on"

## UC-7: Use the CA and certificates of my company

Secure Boot trusts my own root or intermediate CA, and I can renew the signing certificate without new firmware.

How: `SECURE_BOOT_*` and `SIGNING_*` in `.env`: [Your own CA](secure-boot.md#your-own-ca-and-certificates). Design: ADR-7, ADR-10.

- `tests/secureboot-inside.sh`: "first:started second:started"
- `tests/secureboot-inside.sh`: "forged:refused"
- `tests/secureboot.sh`: "keys.sh: refuses a missing intermediate CA, another CA, a forged CA, and a wrong key"
- `tests/files.sh`: "they are the certificates of the settings"
- `tests/unit.sh`: "refuses a file without a certificate"

## UC-8: Use ECDSA keys: P-256, P-384 and P-521

The CA and the certificate that signs programs can have an ECDSA key. The third curve is P-521; "P-512" does not exist.

How: `scripts/keys.sh create p256` (or `p384`, `p521`), or certificates of your own CA. Design: ADR-9.

- `tests/unit.sh`: "keys.sh makes $type keys"
- `tests/secureboot-inside.sh`: "p256:started p384:started p521:started"
- `tests/secureboot-inside.sh`: "ec-forged:refused"
- `tests/secureboot.sh`: "refuses a certificate with ML-DSA-65 or another curve, and more than fits"

## UC-9: Use a post-quantum root CA

The root CA can have an ML-DSA-87 key, with an RSA or ECDSA intermediate CA for what cannot use it yet. Also on the Raspberry Pi 5.

How: [A post-quantum CA](secure-boot.md#a-post-quantum-ca). Design: ADR-8.

- `tests/secureboot-inside.sh`: "pqc:started"
- `tests/secureboot.sh`: "refuses a certificate with ML-DSA-65 or another curve, and more than fits"

Not possible: programs with a post-quantum signature. The boot is not safe against a quantum computer.

## UC-10: Only start my own firmware (signed boot)

A Raspberry Pi 4 or 5 refuses other firmware on the SD card or the TFTP server.

How: build with `signed-boot`, and put the public key in the EEPROM: [Signed boot](secure-boot.md#signed-boot). Design: ADR-7.

- `tests/files.sh`: "boot.img has a valid signature"
- `tests/unit.sh`: "refuses signed boot on a board that cannot check it"

Not tested: the check by the EEPROM.

## UC-11: Measure what starts (trusted boot with a TPM)

On a Compute Blade with a CM4 or CM5, or with a TPM on the GPIO pins, I can bind a disk key to the software that started.

How: the zip `rpi4-uefi-<version>-tpm.zip` or `rpi5-uefi-<version>-tpm.zip` of a release, or build with `tpm`:
[Trusted boot](tpm.md). Design: ADR-11, ADR-15.

- `tests/tpm-inside.sh`: "the program is measured in PCR 4"
- `tests/tpm-inside.sh`: "PCR 4: another value for another program"
- `tests/tpm-inside.sh`: "the same after a second start"
- `tests/secureboot-inside.sh`: "PCR 7 is the same for two certificates of the CA"
- `tests/unit.sh`: "$board: TPM driver"
- `tests/device-tree-inside.sh`: "TPM $want"

Not tested: a real TPM, a Compute Module, and the SPI controllers and pins. On a CM5, Linux finding the TPM through the description
for the standard kernel.

## UC-12: Show my own logo

The firmware shows my logo when it starts, in place of the one of Raspberry Pi. The build checks my image, and makes it smaller or
reduces its colours when needed. When that is not possible it tells me why, and stops.

How: `CUSTOM_BOOT_LOGO` in `.env`: [Custom boot logo](boards.md#custom-boot-logo). Design: ADR-3.

- `tests/unit.sh`: "refuses a logo that does not exist"
- `tests/logo-inside.py`: "a large logo of 3:2 is made smaller"
- `tests/logo-inside.py`: "too many colours are reduced"
- `tests/logo-inside.py`: "a large logo of another shape"
- `tests/logo-inside.py`: "a damaged image"
- `tests/logo.sh`: "a wrong logo stops the build with the reason"

Not tested automatically: the picture on a screen. In the emulator a 1200 x 800 image was shown as 600 x 400 above the text. The emulator
swaps red and blue, also in the standard logo, so the colours have to be seen on a board.

## UC-13: Know what is in the firmware, and build it again

Every build uses the same sources, and lists them with their licences. Everyone may use and change the project.

How: [Versions](versions.md), [Licences](licences.md), [CONTRIBUTING.md](../CONTRIBUTING.md). Design: ADR-2, ADR-12.

- `tests/unit.sh`: "versions.env: base image pinned by digest"
- `tests/unit.sh`: "every driver file names the licence"
- `tests/files.sh`: "$zip is complete"

## UC-14: Work on it with the same tools as everybody

The devcontainer and GitHub Actions use the same fixed versions, and the base image can come from my own registry.

How: [Devcontainer](boards.md#devcontainer), `task validate`. Design: ADR-13.

- `tests/unit.sh`: "every tool has a fixed version"
- `tests/unit.sh`: "the devcontainer uses the registry of .env"

Not tested: building the devcontainer. GitHub Actions does not do that.

## UC-15: See how it fits together

I can see the parts, their connections and how they are used in diagrams that agree with the use cases and decisions.

How: [Architecture](architecture.md). Design: ADR-14.

- `tests/unit.sh`: "the architecture is valid and its pages are up to date"

Not tested: that the model agrees with the code. Who changes the code has to change the model.

## UC-16: Get a release of every change of the firmware

After a merge to `main` that changes the firmware I can download the tested firmware of every board, with a version that says from which month it is. The
version is also the tag of the commit, and the firmware shows it.

How: nothing to do: [Release](versions.md#release). Design: ADR-13, ADR-15, ADR-20.

- `tests/unit.sh`: "the first release of a month has index 0"
- `tests/unit.sh`: "a tag in the old form counts too"
- `tests/unit.sh`: "the month has no leading zero"
- `tests/unit.sh`: "the next release is one higher, also after 9"
- `tests/unit.sh`: "other tags do not count for the version"
- `tests/unit.sh`: "a change of the documentation is not a new firmware"
- `tests/unit.sh`: "a change of a board is a new firmware"
- `tests/unit.sh`: "the release job builds nothing"

Not tested: the steps in GitHub Actions that make the tag and the release. They only run on `main`.

## UC-17: Start Talos on a Compute Module 4

A Raspberry Pi 4 or Compute Module 4 starts a system that needs a device tree, such as Talos, from the network, with all its memory.

How: the zip `rpi4-uefi-<version>-devicetree.zip` of a release, or build with `devicetree`:
[Device tree or ACPI](netboot.md#device-tree-or-acpi). Design: ADR-5, ADR-16.

- `tests/unit.sh`: "rpi4 devicetree: a device tree and all memory"
- `tests/unit.sh`: "rpi4: ACPI by default"
- `tests/unit.sh`: "refuses devicetree on a board without SystemTableMode"

Not tested: Linux or Talos on a board with this firmware. QEMU cannot start a Raspberry Pi 4 build.

## UC-18: Start Talos or Kairos on a Raspberry Pi 5 or Compute Module 5

A Raspberry Pi 5, 500 or CM5 starts a system with the standard Linux kernel, such as Talos, from the network, and that kernel finds
the Ethernet port with the MAC address of the board. One zip works for all of them.

How: `rpi5-uefi-<version>.zip`: [Systems](systems.md). Design: ADR-6, ADR-17.

- `tests/unit.sh`: "rpi5: the device trees of the Compute Module 5"
- `tests/device-tree-inside.sh`: "checked $dtb, PHY"
- `tests/device-tree.sh`: "$BOARD: device trees"

Not tested: a kernel on these device trees, and Talos itself. QEMU cannot start a Raspberry Pi 5.

## UC-19: Start a system from the eMMC of a Compute Module 5

UEFI finds the eMMC of a CM5 and the SD card of a CM5 Lite, so a system that is installed there starts.

How: nothing to do: [Disks of the CM5](systems.md#disks-of-the-cm5). Design: ADR-1, ADR-3, ADR-18.

- `tests/unit.sh`: "rpi5: the patch for the eMMC knows the CM5 and the CM5 Lite"
- `tests/files.sh`: "all ${#files[@]} files are there"

Not tested: the eMMC itself. QEMU has no Raspberry Pi 5, and nobody has tried this patch on a CM5 with this firmware yet. The build
only shows that the patch fits the pinned sources and compiles.

## UC-20: Only reviewed and tested changes reach main

Every change to `main` went through a pull request with a review and all tests, and has a name that says what it is. The history of
`main` is one commit per pull request, and the tags of the releases cannot be moved.

How: [Rules of main](../CONTRIBUTING.md#rules-of-main) and [Names](../CONTRIBUTING.md#names). Design: ADR-15, ADR-19.

- `tests/unit.sh`: "the ruleset of main requires every build of the workflow"
- `tests/unit.sh`: "names: $branch, $title"
- `tests/unit.sh`: "names: refuses $branch, $title"

Not tested: the rulesets on GitHub itself. They are files here, and somebody has to import them after every change.

## UC-21: Choose the boot order of a board

Every board starts from the network when it can, and only then from an SD card, USB or NVMe disk. A system that was installed on the disk
does not change that. I can choose another order per board, and build again.

How: `BOOT_ORDER_RPI3`, `BOOT_ORDER_RPI4` and `BOOT_ORDER_RPI5` in `.env`: [Order](netboot.md#order). Design: ADR-5, ADR-20.

- `tests/netboot-inside.sh`: "a system on the disk: the network is first"
- `tests/netboot-inside.sh`: "an installed system that put itself first: the network is first"
- `tests/netboot-inside.sh`: "nothing on the network: the disk starts"
- `tests/netboot-inside.sh`: "the order with NVMe first: the installed system starts"
- `tests/netboot-inside.sh`: "another order after a rebuild, with the old settings: the disk is first"
- `tests/unit.sh`: "$board: boot order"
- `tests/unit.sh`: "the boot order of .env is for one board"

Not tested: a real board with a real disk, SD cards and USB disks, and a program from the network that stops.

# at-firmware-raspberry-pi

Builds UEFI firmware for the Raspberry Pi, so that it can start a standard arm64 operating system the way a PC does.

| Board | Hardware | Based on | Status |
| --- | --- | --- | --- |
| `rpi3` | Raspberry Pi 3B, 3B+, CM3, Zero 2 W | [TianoCore EDK2](https://github.com/tianocore/edk2-platforms/tree/master/Platform/RaspberryPi) | supported upstream |
| `rpi4` | Raspberry Pi 4B, 400, CM4 | TianoCore EDK2 | supported upstream |
| `rpi5` | Raspberry Pi 5 (C1 and D0), 500, CM5 | [community port](https://github.com/NumberOneGit/rpi5-uefi) | **experimental** |

The firmware is made for [network boot](docs/netboot.md): the same files work for every Raspberry Pi of a type, without an SD
card and without settings to save. It has drivers for the built-in Ethernet port of every board. Those for the Raspberry Pi 3
and 5 are new, made for this project, and **not tested on real hardware yet**.

Read [Raspberry Pi 5](docs/boards.md#raspberry-pi-5) before you use that one.

## Start

You need Docker, `zip` and `unzip`. Everything is compiled in a container. Or open the repository in its
[devcontainer](docs/boards.md#devcontainer), which has all the tools.

```sh
scripts/firmware.sh list
scripts/firmware.sh build rpi4        # makes build/rpi4/release/
tests/files.sh rpi4                   # check the files
scripts/firmware.sh build-emulator && tests/netboot.sh   # test the network boot
```

With [Task](https://taskfile.dev) installed, `task --list` shows the same commands as tasks.

## Install it on a Raspberry Pi

1. Format the first partition of an SD card or USB drive as FAT32.
2. Unpack `build/<board>/release/<board>-uefi-<version>.zip` in the root of that partition.
3. Start the Raspberry Pi from it. Press Esc for the setup screen, F1 for the UEFI shell.

The firmware keeps its settings in `RPI_EFI.fd` itself, so replacing that file resets them.

## Documentation

- [Use cases](docs/use-cases.md): what it is for, and the tests that show that it works
- [Decisions](docs/decisions.md): why it is built like this
- [Architecture](docs/architecture.md): the parts and how they work together, in diagrams
- [Systems](docs/systems.md): which zip for which system, such as Talos on a Raspberry Pi 5 or CM5
- [Network boot](docs/netboot.md): how it works, setting it up, the settings
- [Secure Boot and signed boot](docs/secure-boot.md): only start software that you signed, with your own CA if you have one
- [Trusted boot with a TPM](docs/tpm.md): for a TPM on the GPIO pins, such as in a Compute Blade
- [Boards](docs/boards.md): what works on each board, your own boot logo, debug builds, tests, adding a board
- [Versions](docs/versions.md): update the sources, how releases are made
- [Licences](docs/licences.md): of this project and of what is in the firmware

## Layout

```text
versions.env      pinned sources
.env.example      settings; copy to .env
boards/<name>/    board.env (what to build) and config.txt (what the Raspberry Pi reads first)
builder/          the Dockerfile that compiles everything, its scripts, patches for EDK2, and the network and TPM drivers
scripts/          firmware.sh builds a board, keys.sh makes the keys and signs programs, tools.sh
                  installs the tools, version.sh prints the version of the next release
keys/             your keys; not in Git
tests/            see docs/boards.md
compose.yaml      the devcontainer, with .devcontainer/
.github/          GitHub Actions
```

## Contribute

Everyone can contribute: [CONTRIBUTING.md](CONTRIBUTING.md) has what to know. Tests on real hardware help the most, above all of
the new drivers for the Raspberry Pi 3 and 5.

## Licence

This project is open source, under the [BSD-2-Clause-Patent](LICENSE) licence, the same as EDK2. The firmware that it builds also
has parts with other licences, and the boot files of Raspberry Pi in it are not open source: see [Licences](docs/licences.md).

This is not a product of Raspberry Pi Ltd, and it is not endorsed by them. Raspberry Pi is their trademark.

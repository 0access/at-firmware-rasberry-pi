# Boards

## All boards

- The firmware shows itself on HDMI and on the serial port (115200 8N1).
- `scripts/firmware.sh build <board> debug` makes a build that logs to the serial port. It starts more slowly, and on
  the Raspberry Pi 3 and 4 it has no TLS (no HTTPS boot), because it would not fit otherwise.
- The firmware shows the Raspberry Pi logo when it starts, or [your own](#custom-boot-logo).

### Custom boot logo

Set `CUSTOM_BOOT_LOGO` in `.env` to a PNG, JPEG or BMP file, or build with
`CUSTOM_BOOT_LOGO=boards/logo.png scripts/firmware.sh build rpi4`. The build checks the image before it starts with the rest:

| The image | What the build does |
| --- | --- |
| at most 600 x 400 pixels | keeps its size, whatever its shape is |
| larger, with the shape 3:2 (such as 1200 x 800) | makes it 600 x 400 |
| larger, with another shape | **stops**, and says which size of background makes it 3:2 |
| more than 256 colours | reduces them to 256 |
| transparent | puts it on black, the colour of the screen |
| damaged, empty, completely black, or another type of file | **stops**, and says why |

A build that stops here does not change the files of an earlier build. `tests/logo.sh` tests all of this.

GitHub Actions does not have your `.env`: commit the file, and set `CUSTOM_BOOT_LOGO` in `.env.example`.

## Raspberry Pi 3 and 4

Both have PXE, HTTP and iSCSI boot with the built-in Ethernet port. The driver for the port of the Raspberry Pi 3 is in
`builder/network/UsbLanDxe`. See [Network boot](netboot.md).

The Raspberry Pi 4 uses all its memory. The standard firmware stops at 3 GB, for old systems that cannot handle more; set
`RamLimitTo3GB=1` in `boards/rpi4/board.env` for those.

TF-A, the code that runs before UEFI, is the binary that TianoCore publishes in edk2-non-osi.

## Raspberry Pi 5

TianoCore does not support the Raspberry Pi 5. This build uses the sources of
[NumberOneGit/rpi5-uefi](https://github.com/NumberOneGit/rpi5-uefi), which continues the
[first port](https://github.com/worproject/rpi5-uefi) after that stopped. TF-A is built from source.

| Works according to that project | Does not work |
| --- | --- |
| HDMI, serial port, USB, SD card, NVMe (PCIe) | Fan control and GPIO of the RP1 chip |
| Clock, random numbers | eMMC of the CM5: only with our patch from its `emmc` branch ([Systems](systems.md#disks-of-the-cm5)) |

This project adds a driver for the built-in Ethernet port (`builder/network/Rp1EthernetDxe`) and one for a
[TPM](tpm.md). See [Network boot](netboot.md#raspberry-pi-5).

Known problems, from its [issues](https://github.com/NumberOneGit/rpi5-uefi/issues):

- Settings may be lost after a restart (issue 29).
- Some D0 boards show no picture (issue 30). Update the EEPROM to 2025-06-09 or later first.
- Linux needs `ECAM Compatibility Mode` set to `AMAZON GRAVITON` for PCIe, under Device Manager > Raspberry Pi
  Configuration > ACPI / Device Tree.

## What the tests cover

| Test | What it does |
| --- | --- |
| `tests/unit.sh` | checks the pins and the board definitions |
| `tests/logo.sh` | checks and converts all kinds of images for the custom boot logo |
| `tests/files.sh` | checks the files of a build: complete, valid, and they fit in memory |
| `tests/device-tree.sh` | the device trees of the Raspberry Pi 5 and CM5 for the standard Linux kernel, without starting a kernel |
| `tests/boot.sh` | starts the Raspberry Pi 3 build in an emulator (QEMU), up to the boot prompt. Not for a debug build |
| `tests/netboot.sh` | boots from the network with our boot manager, on the standard arm64 machine of QEMU, and with our Ethernet drivers |
| `tests/secureboot.sh` | with a CA of its own: signed programs start and others do not, on the same machine |
| `tests/tpm.sh` | the TPM drivers on simulated SPI buses, and the measurements on the same machine |

The last two can also run with the EDK2 of the Raspberry Pi 5: `tests/secureboot.sh build/emulator/pi5`.

QEMU has no Raspberry Pi 5. It lacks the random number generator and the network port of the Raspberry Pi 4, and its USB
does not work with the driver of the Raspberry Pi 3. So the drivers of the boards themselves are mostly not tested: test
every new version on a real board.

Our own drivers are tested as far as that goes:

| Driver | Tested with | Not tested |
| --- | --- | --- |
| Ethernet, Raspberry Pi 3 | the two USB chips, played by `tests/usb-lan.py` | the chips themselves, and the USB controller of the board |
| Ethernet, Raspberry Pi 5 | another board in QEMU with the same Ethernet controller | what is in the RP1 around it: clocks, reset and delays of the PHY |
| TPM, all boards | a simulated SPI bus with an emulated TPM behind it | the SPI controllers and pins themselves |

## Devcontainer

`.devcontainer/devcontainer.json` uses `compose.yaml` in the root, because Docker Compose reads the `.env` next to it. The
base image is `REGISTRY_DHI_IO`/`DEVCONTAINER_BASE` from `.env`. The default is a Docker Hardened Image: run
`docker login dhi.io` first, or use the image without a login that is in `.env.example`. After a change, rebuild the container.

The tools in it have fixed versions, in `scripts/tools.txt`. GitHub Actions uses the same ones.

The devcontainer uses the Docker of your computer through its socket. Whoever can use that socket controls Docker on your
computer, so only open code you trust in it.

Without the devcontainer: `task tools:install` (Homebrew on a Mac, fixed versions on Linux).

## Add a board

Make `boards/<name>/board.env` and `boards/<name>/config.txt`; an existing board is the example. Add `BOOT_ORDER_<NAME>` to
`.env.example`, and the name to the matrix in `.github/workflows/build.yml`. `SOURCES` is the prefix of the pins in `versions.env`, and `PLATFORM` the
folder in `edk2-platforms/Platform/RaspberryPi`. `NETWORK_DRIVER` is a folder in `builder/network`, when EDK2 has no driver
for the Ethernet port.

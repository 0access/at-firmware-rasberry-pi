# Systems

Which zip to use for which operating system, and what to know about it. **No system has been started on a real board with this
firmware yet**: the tests only check the files ([what the tests cover](boards.md#what-the-tests-cover)).

| Board | Zip | What the system gets |
| --- | --- | --- |
| Raspberry Pi 4, 400, CM4 | `rpi4-uefi-<version>.zip` | ACPI: Windows, VMware ESXi, most Linux distributions |
| Raspberry Pi 4, 400, CM4 | `rpi4-uefi-<version>-devicetree.zip` | a device tree: Talos, Kairos ([why](netboot.md#device-tree-or-acpi)) |
| Raspberry Pi 5, 500, CM5 | `rpi5-uefi-<version>.zip` | a device tree, for the kernel of Raspberry Pi and the standard kernel |
| CM4 or CM5 with a TPM, such as in a Compute Blade | `rpi4-uefi-<version>-tpm.zip`, `rpi5-uefi-<version>-tpm.zip` | a device tree, and the TPM ([Trusted boot](tpm.md)) |

## Talos and Kairos on a Raspberry Pi 5 or CM5

These use the standard Linux kernel, not the one of Raspberry Pi. Start the arm64 image for UEFI ("metal") from the network, like on a
PC. The same zip works for the Raspberry Pi 5, the 500 and every CM5: the boot loader of the board chooses the device tree.

The kernel needs drivers for the RP1 chip, which has the Ethernet and USB ports. They came into the standard kernel step by step,
from Linux 6.17 on: check that the kernel of your version of Talos or Kairos has them. Without them the system has no network and no
USB.

### The device tree for the standard kernel

The device tree of Raspberry Pi describes the RP1 chip in a way that only their own kernel understands. The firmware adds a second
description for the standard kernel (`builder/devicetree/rp1-nexus.dts`), and fills in the MAC address and the address of the PHY
when it starts: the PHY is at address 1 on a Raspberry Pi 5 and at 0 on a CM5. Each kernel ignores the description of the other.

The port is `end0` in the standard kernel. Without the second description it has no network at all.

### Disks of the CM5

| Disk | UEFI | Linux |
| --- | --- | --- |
| NVMe | yes | yes |
| USB | yes | yes, with the RP1 drivers |
| eMMC | yes, with a patch: **not tested on a CM5 yet** | depends on the kernel |
| SD card of a CM5 Lite on a carrier board | yes, with the same patch, also not tested | depends on the kernel |

The port that this build uses ([Raspberry Pi 5](boards.md#raspberry-pi-5)) has no eMMC yet. Its `emmc` branch has a fix for the CM5 and CM5
Lite, which `builder/patches/pi5/0002-emmc-of-the-compute-module-5.patch` adds (ADR-18): the eMMC has no card detect and only 1.8 V.

When UEFI does not find the eMMC on your CM5, start the system from the network on every start, or install it on NVMe or USB.
A debug build shows the SD and eMMC controller on the serial port. Please report what you see.

The firmware itself can be on the eMMC: the boot loader of the board reads it, not UEFI.

### A TPM with the standard kernel

Build with `tpm` ([Trusted boot](tpm.md)). On the Raspberry Pi 5 and CM5 the build also turns on the SPI bus and the TPM in the
description for the standard kernel, so that Talos can find the TPM (not tested yet). The overlay of Raspberry Pi in `config.txt` does the
same for their kernel.

## Talos on a Raspberry Pi 4 or CM4

Use the zip with `-devicetree`: [Device tree or ACPI](netboot.md#device-tree-or-acpi). The option `tpm` gives a device tree too,
and the standard kernel has drivers for the SPI bus of the Raspberry Pi 4.

## With Secure Boot

Talos is started through iPXE: sign both, see [Secure Boot](secure-boot.md#secure-boot).

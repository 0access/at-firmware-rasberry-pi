# Network boot

A Raspberry Pi without any storage can load this firmware from a TFTP server, and then start an operating system from the
network. One set of files works for every Raspberry Pi of the same type.

## What is different from the standard firmware

The firmware keeps its settings in the file `RPI_EFI.fd` on the SD card. A Raspberry Pi that loads that file over TFTP has
nowhere to save them, so it starts with the default settings every time
([pftf/RPi4 issue 131](https://github.com/pftf/RPi4/issues/131)). Copying the file from a Raspberry Pi with the right
settings does not help: the boot options in it contain the MAC address of that one
([issue 59](https://github.com/pftf/RPi4/issues/59)).

| Standard firmware | This firmware |
| --- | --- |
| Does not look for network boot options by itself. It restarts to add them, which never ends without storage | Finds all boot options, network included, on every start |
| Starts from a disk before the network | Starts in the order that you choose: the network first by default |
| Keeps the boot options of the Raspberry Pi that the file came from | Replaces them by those of the Raspberry Pi it runs on |
| Stops with a question when nothing starts | Keeps looking for devices and trying, until you press a key |
| Settings are made on the screen | Defaults are in Git, in `boards/<name>/board.env` |

The firmware still cannot save settings over the network: changes in the setup screen are gone after a restart when
there is no SD card. Put them in `board.env` and build again.

## Order

`.env` has a list for every board of what it starts from, first to last. Change it and build again:

```sh
BOOT_ORDER_RPI4="network sd usb nvme"      # the default: ask the network first, then the disks
BOOT_ORDER_RPI5="nvme network"             # start the system on the NVMe disk, and the network when there is none
```

The defaults are in `.env.example`. GitHub Actions does not have your `.env`, so the releases have the order of `.env.example`.

| Name | What it is |
| --- | --- |
| `network` | PXE and HTTP, over IPv4 and IPv6, also with a USB adapter |
| `sd` | SD card or eMMC |
| `usb` | USB disk or stick |
| `nvme` | NVMe disk. The Raspberry Pi 3 has none |

What is not in the list, such as a disk over iSCSI, is still tried, but last. A disk without a system is skipped.

The firmware sets this order on every start, also when it was saved in another order or an installed system put itself first. So the setup
screen and `efibootmgr` only change the order within one kind of device. `BootNext` (`efibootmgr --bootnext`) still works, for one start.
This is not the `BOOT_ORDER` in the EEPROM of the Raspberry Pi 4 and 5: that one says where the firmware itself comes from.

With the network first, the server decides what a machine does:

- **Install only once.** A server that always offers an installer installs the machine again on every start. Let it offer that only to
  machines that have to be installed.
- **Start from the disk.** The server gives no boot file, or its program stops with an error, such as `exit 1` in iPXE. A program that
  stops without an error, such as `exit`, opens the setup screen: that is how EDK2 works, and we have not tested this step.
- **Without a server** the start takes longer, because every network option has to give up before the disk gets its turn.

## Set it up

1. Let the Raspberry Pi boot from the network. On a Raspberry Pi 4 and 5 this is `BOOT_ORDER` in the EEPROM, for
   example `0xf21`: SD card, then network, then again
   ([documentation](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#raspberry-pi-bootloader-configuration)).
   The Raspberry Pi 5 can do this step, but see [below](#raspberry-pi-5).
2. Put the contents of the zip in the root of the TFTP server. The Raspberry Pi first looks in a folder with its serial
   number, for example `9ffefdef/`, so one machine can have files of its own.
3. Point DHCP at that server. The Raspberry Pi asks twice: first its own boot loader, which wants the files of the zip, and
   then UEFI, which wants an EFI program such as iPXE. UEFI sends the vendor class `PXEClient:Arch:00011`.

An SD card or USB drive with only the files of the zip also works. Then the settings are saved on it.

## Settings

`SETTINGS` in `boards/<name>/board.env` has the defaults, as `<name>=<number>`. The names are the variables in the `.dsc` file
of the platform, in `edk2-platforms/Platform/RaspberryPi`; the build stops when a name does not exist.

| Setting | Boards | Value |
| --- | --- | --- |
| `Timeout` | all | seconds to press a key |
| `BootDiscoveryPolicy` | 4, 5 | 0: find no devices, 1: only the network, 2: all. The Raspberry Pi 3 always does 2 |
| `RamLimitTo3GB` | 4 | 1: use only 3 GB of memory, for old operating systems; here 0 |
| `SystemTableMode` | 4, 5 | how the hardware is described to the system; 0: ACPI, 1: both, 2: device tree |

### Device tree or ACPI

The Raspberry Pi 4 gives the system ACPI by default: Windows, VMware ESXi and most Linux distributions start with it. With ACPI,
Linux does not see all hardware. On a Compute Module 4 the USB 2.0 controller is missing, so a system on a USB disk, such as Talos,
finds no disk to install on.

Build with the option `devicetree` for those (`SystemTableMode=2`). The memory limit stays off. Every release has this build as
`rpi4-uefi-<version>-devicetree.zip`. The Raspberry Pi 5 always gives a device tree, and the option `tpm` also chooses one.

```sh
scripts/firmware.sh build rpi4 devicetree      # makes build/rpi4/release-devicetree/
```

## Network adapters

| Board | Built-in Ethernet | USB adapters |
| --- | --- | --- |
| Raspberry Pi 3 | yes, with our driver | ASIX AX88772, and adapters that use CDC-ECM, CDC-NCM or RNDIS |
| Raspberry Pi 4 | yes | CDC-ECM, CDC-NCM or RNDIS |
| Raspberry Pi 5 | yes, with our driver | CDC-ECM, CDC-NCM or RNDIS |

The drivers for the Raspberry Pi 3 and 5 are only [tested in an emulator](boards.md#what-the-tests-cover). They are for the
LAN9514 of the 3B, the LAN7515 of the 3B+, and the port of the 5 and CM5. The CM3 and Zero 2 W have no Ethernet.

Try a USB adapter before you buy more of them: none has been tested with this firmware. Many adapters only use one of these
standards after a driver of their maker has switched them, and the RNDIS driver of EDK2 does not receive anything from
adapters that follow that standard strictly.

### Raspberry Pi 5

The project that this build is based on has no driver for the Ethernet port
([issue 34](https://github.com/NumberOneGit/rpi5-uefi/issues/34)), so we made one. When it does not work on your board, make a
debug build and look at the serial port for lines that start with `Gem:` or `Rp1Ethernet:`

| Last line | What it means |
| --- | --- |
| nothing | UEFI did not find the RP1 chip |
| `Rp1Ethernet: no MAC address` or `the PLL does not start` | the board or its EEPROM does something unexpected |
| `Gem: no PHY` | the PHY did not come out of reset |
| `Gem: controller at ...: Success`, and no link | the cable, the switch, or the PHY |
| `Gem: link, 1000 Mbit/s`, but no address from DHCP | if DHCP itself works: the delays in the PHY |

A USB adapter still works next to it.

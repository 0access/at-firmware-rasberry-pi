# Trusted boot with a TPM

With a TPM 2.0 chip, the firmware *measures* everything that it starts (measured boot, or trusted boot). It does not stop
anything. The TPM keeps the measurements in registers (PCRs), so a secret such as a disk key can be bound to them: the TPM only
gives it when the same software was started. [Secure Boot](secure-boot.md) does stop unknown software, and both work together.

This works on every board, with an Infineon SLB9670 or compatible chip on SPI bus 0, chip select 1 (GPIO 7 to 11). The
[Compute Blade](https://docs.computeblade.com/blog/2024/12/30/hardware_security) has that in its Dev and TPM versions, and
modules for the GPIO pins use the same place.

**Not tested on real hardware yet.** The drivers are tested against simulated SPI buses, and the measurements in QEMU.

## Compute Modules

The CM4 and CM5 have the chip of the Raspberry Pi 4 and 5, and GPIO 7 to 11 on their connector. So the same builds work for them:
`rpi4 tpm` for a CM4, and `rpi5 tpm` for a CM5. Every release has both: `rpi4-uefi-<version>-tpm.zip` and
`rpi5-uefi-<version>-tpm.zip`. The carrier board has to connect the TPM to those pins, as the Compute Blade does.

| | CM4 | CM5 |
| --- | --- | --- |
| UEFI measures | `builder/tpm/Tpm2DeviceLib/Spi.c` | `Rp1Spi.c`, through the RP1 chip |
| the kernel of Raspberry Pi | the overlay `tpm-slb9670` in `config.txt` | the same |
| the standard kernel, such as Talos | the same overlay | the SPI bus and TPM in `rp1-nexus` ([Systems](systems.md#a-tpm-with-the-standard-kernel)) |

Not tested on a Compute Module either.

## Build

```sh
scripts/firmware.sh build rpi4 tpm                          # for the Compute Blade with a CM4; rpi5 for a CM5, also rpi3
scripts/firmware.sh build rpi4 secure-boot signed-boot tpm  # with everything
```

Compared to the normal build:

- It uses GPIO 7 to 11 for the TPM. Do not use this build on a board with something else on those pins.
- `config.txt` has `dtoverlay=tpm-slb9670`, the line from the manual of the Compute Blade.
- The operating system gets a device tree and not ACPI (`SystemTableMode=2`), because Linux can only find this TPM that way.
  The Raspberry Pi 3 always gives it both.
- On the Raspberry Pi 5 it has the code for Secure Boot, which the other boards always have. It stays off without keys.

Without a TPM, the firmware starts as usual and measures nothing.

## What is measured

| PCR | What |
| --- | --- |
| 0 | the version of this firmware, and its drivers |
| 1 | boot options |
| 4 | the programs that UEFI starts, such as iPXE or a Linux boot loader |
| 5 | the partition table, when it starts from a disk |
| 7 | Secure Boot: on or off, its keys, and which key was used |

PCR 7 gets the certificate from `SECURE_BOOT_DB` that allowed the program. With [your own CA](secure-boot.md#your-own-ca-and-certificates)
that is the CA, so the value stays the same when you sign a new version, also with a new certificate of that CA. This makes
PCR 7 the best one to bind a disk key to. The TPM itself needs no certificates from you.

What the program does after that, such as loading a kernel, is only measured if that program does it.

The firmware cannot prove that it is genuine itself: changed firmware can write the values of the original. The first files
(the boot loader of the Raspberry Pi, `config.txt`, TF-A and the part that unpacks the drivers) are not measured either. Add
[signed boot](secure-boot.md#signed-boot) to protect all of those.

## Check it on the board

In Linux, with `tpm2-tools`:

```sh
ls /dev/tpmrm0
tpm2_pcrread sha256:0,1,4,7
tpm2_eventlog /sys/kernel/security/tpm0/binary_bios_measurements
```

Restart, and compare the values. They must be the same after a restart and after turning the power off and on. If they change
with every restart, the board does not reset its TPM and the measurements add up: then only use the values after power on.

PCR 0 changes with every new version of this firmware. If you bind a disk key to it, keep another way to open the disk.

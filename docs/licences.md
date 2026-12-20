# Licences

## This project

Everything in this repository is under [BSD-2-Clause-Patent](../LICENSE). You can use it, change it and pass it on, also in a
product, when you keep the licence text with it. The contributors also give you a licence for patents they have on their part.

EDK2 has the same licence. So the drivers and patches here can go into EDK2 itself, and code of EDK2 can come here.

## The firmware

The build downloads the sources and combines them, so these are not in this repository. What is in a zip file:

| Part | Licence that applies | Compatible |
| --- | --- | --- |
| EDK2, edk2-platforms, the Raspberry Pi 5 port | BSD-2-Clause-Patent | the same licence |
| TF-A | BSD-3-Clause, with small parts under BSD, MIT and zlib licences | yes |
| OpenSSL | Apache-2.0 | yes |
| libfdt | BSD-2-Clause (or GPL 2.0 or later; we take the first) | yes |
| Transfer List Library (not on the Raspberry Pi 5) | MIT (or GPL 2.0 or later; we take the first) | yes |
| LZMA decompression | public domain | yes |
| Device trees (`*.dtb`, `*.dtbo`) | GPL 2.0 | yes, as separate files: they are not part of `RPI_EFI.fd` |
| Boot files of Raspberry Pi (`start*.elf`, `fixup*.dat`, `bootcode.bin`) | `LICENCE.broadcom` | separate files, **not open source** |
| Raspberry Pi logo | [trademark rules](https://www.raspberrypi.com/trademark-rules/) | a picture, **not open source** |

What that means when you pass on a build:

- Pass on the whole zip file. The folder `licences/` in it has the texts that these licences ask for, and
  `licences/README.txt` has the place of the source code of the device trees.
- The boot files may only be used with a Raspberry Pi, and not changed. The Raspberry Pi 5 does not need them.
- TianoCore has permission to use the Raspberry Pi logo. That is not a permission for you: use
  [your own logo](boards.md#custom-boot-logo) for a product, or ask Raspberry Pi.
- `NumberOneGit/rpi5-uefi` itself has no licence file. This build does not use files of that repository, only the sources it
  points to, and those have a licence in every source file.

## Tools

Docker, GCC, the Debian packages, and QEMU, GRUB, iPXE, swtpm and sbsigntool for the tests have licences of their own, most of
them the GPL. They only run; nothing of them is in the firmware, except the support code of GCC, which has an
[exception](https://www.gnu.org/licenses/gcc-exception-3.1.html) for that. Do not publish the test image without looking at
their licences.

## Adding code

- Code under BSD, MIT, ISC, zlib or Apache-2.0 licences can go into the firmware. Keep its copyright notice in the file, add its
  text in `builder/licences.sh`, and add it to the table above.
- Code under the GPL or LGPL cannot: not copied, and not rewritten line by line. Linux and U-Boot are GPL. You can look up facts
  about the hardware there, such as the address of a register.

This is how we read the licences, not legal advice.

#!/bin/bash
# Collect the licences of everything that is in the firmware into /out: docs/licences.md.
set -euo pipefail
mkdir -p /out
edk2=/src/edk2
raspberrypi=/src/edk2-non-osi/Platform/RaspberryPi
cp /LICENSE /out/LICENSE.txt
cp $edk2/License.txt /out/edk2.txt
cp $edk2/CryptoPkg/Library/OpensslLib/openssl/LICENSE.txt /out/openssl.txt
# the licence file of libfdt is a template: the names are in the source files
fdt=$edk2/MdePkg/Library/BaseFdtLib/libfdt
{ grep -hoE 'Copyright \(C\) .*' $fdt/libfdt/*.[ch] | sort -u; echo; sed -n '/^Redistribution/,$p' $fdt/BSD-2-Clause; } > /out/libfdt.txt
if [ -f /src/tfa/license.rst ]; then cp /src/tfa/license.rst /out/tf-a.txt   # built from source
else cp "$raspberrypi/$PLATFORM/TrustedFirmware/License.txt" /out/tf-a.txt; fi
# the older EDK2 of the Raspberry Pi 5 has its own code for this
libtl=
if [ -d $edk2/MdePkg/Library/ArmTransferListLib ]; then
  cp $edk2/MdePkg/Library/ArmTransferListLib/libtl/LICENSE-MIT.md /out/libtl.txt
  libtl='
  libtl.txt         the Transfer List Library (MIT)'
fi
overlay=
if [ -n "$DEVICE_TREE_OVERLAY" ]; then
  cp /devicetree/LICENSE-MIT.txt "/out/$DEVICE_TREE_OVERLAY.txt"
  overlay="
  $DEVICE_TREE_OVERLAY.txt     overlays/$DEVICE_TREE_OVERLAY.dtbo, our own (BSD-2-Clause-Patent and MIT)"
fi
logo=
if [ ! -f /src/logo/Logo.bmp ]; then
  cp $raspberrypi/Drivers/LogoDxe/License.txt /out/logo.txt
  logo='
  logo.txt          the Raspberry Pi logo in it: a trademark, with its own rules'
fi
cat > /out/README.txt <<END
Licences of the files on this boot partition

RPI_EFI.fd has code from:
  LICENSE.txt       the project that built it, with its drivers (BSD-2-Clause-Patent)
  edk2.txt          EDK2, the UEFI firmware (BSD-2-Clause-Patent)
  openssl.txt       OpenSSL (Apache-2.0)
  libfdt.txt        libfdt (BSD-2-Clause)$libtl
  tf-a.txt          TF-A, the code that runs before UEFI (BSD-3-Clause)$logo

${overlay:+Separate files:$overlay

}The other device trees (*.dtb, *.dtbo) are part of Linux, under the GPL 2.0: ../COPYING.linux
Their source code:
$(sort -u /linux-sources | sed 's/^/  /')

The boot files of Raspberry Pi (bootcode.bin, start*.elf, fixup*.dat), if they are here, are not open source.
You may pass them on unchanged, for use with a Raspberry Pi: ../LICENCE.broadcom
END
for file in /out/*; do [ -s "$file" ] || { echo "$file is empty"; exit 1; }; done

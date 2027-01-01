#!/bin/bash
# Build firmware for a machine of QEMU with the boot manager of the Raspberry Pi in it, for the tests. Usage: build-emulator <machine>
#
#   virt     the standard arm64 machine, for tests/netboot.sh, secureboot.sh and tpm.sh: /out/QEMU_EFI.fd and QEMU_VARS.fd, and
#            QEMU_EFI_NVME.fd with the NVMe disk before the network in the boot order
#   versal   xlnx-versal-virt, for tests/netboot.sh: it has the Ethernet controller of the Raspberry Pi 5: /out/VERSAL_EFI.fd
set -eo pipefail   # no -u: edksetup.sh uses variables that are not set
export WORKSPACE=/src
export PACKAGES_PATH=/src/edk2:/src/edk2-platforms:/src/edk2-non-osi
export GCC_AARCH64_PREFIX=aarch64-linux-gnu-
machine=$1
set --   # edksetup.sh would take the argument for its own
cd /src
git -C edk2-platforms apply --verbose /patches/all/*.patch

pkg=edk2/ArmVirtPkg
rpi=Platform/RaspberryPi/Library/PlatformBootManagerLib/PlatformBootManagerLib.inf
drivers=(MdeModulePkg/Universal/BootManagerPolicyDxe/BootManagerPolicyDxe.inf)
flags=(-D TTY_TERMINAL=TRUE -D NETWORK_SNP_ENABLE=TRUE)
if [ "$machine" = virt ]; then
  platform=ArmVirtQemu
  drivers+=(Platform/RaspberryPi/Network/UsbLanDxe/UsbLanDxe.inf)
  for name in NetworkCommon UsbCdcEcm UsbCdcNcm UsbRndis; do drivers+=("MdeModulePkg/Bus/Usb/UsbNetwork/$name/$name.inf"); done
  flags+=(-D SECURE_BOOT_ENABLE=TRUE)
else
  # EDK2 has no platform for this machine, but the one that QEMU starts as a kernel finds most in the device tree. What is
  # different: the address of the device tree, and there is no clock, no flash for the settings and no fw_cfg. Map the serial
  # ports in place of fw_cfg: the second one gets the debug output.
  platform=ArmVirtQemuKernel
  drivers+=(Platform/RaspberryPi/Network/Rp1EthernetDxe/VersalEthernetDxe.inf)
  sed -i 's#\(PcdDeviceTreeInitialBaseAddress|\)0x40000000#\10x08000000#; s#\(PcdEmuVariableNvModeEnable|\)FALSE#\1TRUE#
    /ArmVirtPL031FdtClientLib/d' $pkg/$platform.dsc
  sed -i 's#\( RealTimeClockLib|\).*#\1EmbeddedPkg/Library/VirtualRealTimeClockLib/VirtualRealTimeClockLib.inf#' $pkg/ArmVirt.dsc.inc
  sed -i 's#^  Status = RETURN_NOT_FOUND;#  *FwCfgBase = 0xFF000000;\n  *FwCfgSize = 0x20000;\n  Status = RETURN_SUCCESS;#' \
    $pkg/Library/QemuVirtMemInfoLib/QemuVirtMemInfoLib.c
  for change in "|0x08000000 $platform.dsc" "PcdEmuVariableNvModeEnable|TRUE $platform.dsc" \
      "VirtualRealTimeClockLib.inf ArmVirt.dsc.inc" "0xFF000000 Library/QemuVirtMemInfoLib/QemuVirtMemInfoLib.c"; do
    grep -qF "${change% *}" "$pkg/${change#* }" || { echo "no place for ${change% *} in ${change#* }"; exit 1; }
  done
fi
sed -i -E "s#^( *PlatformBootManagerLib\|).*#\1$rpi#; s#(PcdPlatformBootTimeOut\|L\"Timeout\".*\|)[0-9]+(\r?)\$#\12\2#" $pkg/$platform.dsc
grep -q "$rpi" $pkg/$platform.dsc
# the same OpenSSL as the boards (configure.py)
openssl=OpensslLibFull
[ ! -f edk2/CryptoPkg/Library/OpensslLib/OpensslLibFullLite.inf ] || openssl=OpensslLibFullLite
sed -i -E "s#OpensslLib/OpensslLib(Crypto)?\.inf#OpensslLib/$openssl.inf#" $pkg/ArmVirt.dsc.inc
grep -q $openssl.inf $pkg/ArmVirt.dsc.inc
{
  printf '\n[PcdsDynamicDefault.common]\n'
  printf '  gEfiMdeModulePkgTokenSpaceGuid.PcdBootDiscoveryPolicy|2\n'
  printf '  gRaspberryPiTokenSpaceGuid.PcdPlatformResetDelay|0\n  gRaspberryPiTokenSpaceGuid.PcdSdIsArasan|0\n'
  printf '\n[BuildOptions]\n  GCC:*_*_*_CC_FLAGS = -DRPI_MODEL=4\n\n[Components.common]\n'
  printf '  %s\n' "${drivers[@]}"
} >> $pkg/$platform.dsc
printf '  INF %s\n' "${drivers[@]}" >> $pkg/ArmVirtQemuFvMain.fdf.inc
if [ "$machine" = virt ]; then
  # the file depends on the version of EDK2
  security=$(grep -l 'DxeImageVerificationLib.inf' $pkg/ArmVirt.dsc.inc $pkg/$platform.dsc)
  add-tpm Mmio $pkg/$platform.dsc $pkg/ArmVirtQemuFvMain.fdf.inc "$security"
fi

# shellcheck disable=SC1091  # it is in the container
. edk2/edksetup.sh
# compile <boot order>
compile() {
  build -a AARCH64 -t GCC -b DEBUG -n "$(nproc)" -p ArmVirtPkg/$platform.dsc --pcd "gRaspberryPiTokenSpaceGuid.PcdBootOrder=$1" "${flags[@]}"
}
compile "network sd usb nvme"
mkdir -p /out
if [ "$machine" = virt ]; then
  cp Build/$platform-AArch64/DEBUG_GCC/FV/QEMU_{EFI,VARS}.fd /out/
  compile "nvme network"
  cp Build/$platform-AArch64/DEBUG_GCC/FV/QEMU_EFI.fd /out/QEMU_EFI_NVME.fd
else cp Build/$platform-AArch64/DEBUG_GCC/FV/QEMU_EFI.fd /out/VERSAL_EFI.fd; fi

#!/bin/bash
# Build the UEFI firmware of one platform into /out/RPI_EFI.fd.
set -eo pipefail   # no -u: edksetup.sh uses variables that are not set
export WORKSPACE=/src
export PACKAGES_PATH=/src/edk2:/src/edk2-platforms:/src/edk2-non-osi
export GCC_AARCH64_PREFIX=aarch64-linux-gnu-
read -ra flags <<< "$EDK2_FLAGS"
[ ! -f /src/tfa/bl31.bin ] || flags+=(-D TFA_BUILD_ARTIFACTS=/src/tfa)
dsc=edk2-platforms/Platform/RaspberryPi/$PLATFORM/$PLATFORM.dsc
cd /src
shopt -s nullglob   # not every source has patches of its own
git -C edk2-platforms apply --verbose /patches/all/*.patch "/patches/${SOURCES,,}"/*.patch
configure "$dsc"
[ -z "$TPM_BUS" ] || add-tpm "$TPM_BUS" "$dsc" "${dsc%.dsc}.fdf" "$dsc"
[ ! -f logo/Logo.bmp ] || cp logo/Logo.bmp edk2-non-osi/Platform/RaspberryPi/Drivers/LogoDxe/Logo.bmp
# shellcheck disable=SC1091  # it is in the container
. edk2/edksetup.sh
# edk2 puts the quotes around the two strings itself
build -a AARCH64 -t GCC -b "$TARGET" -n "$(nproc)" \
  -p "$dsc" \
  --pcd "gEfiMdeModulePkgTokenSpaceGuid.PcdFirmwareVendor=L$VENDOR" \
  --pcd "gEfiMdeModulePkgTokenSpaceGuid.PcdFirmwareVersionString=L$VERSION" \
  --pcd "gRaspberryPiTokenSpaceGuid.PcdBootOrder=$BOOT_ORDER" \
  "${flags[@]}"
install -D -m 0644 "Build/$PLATFORM/${TARGET}_GCC/FV/RPI_EFI.fd" /out/RPI_EFI.fd

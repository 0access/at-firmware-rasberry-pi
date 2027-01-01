# check=skip=InvalidDefaultArgInFrom
# Builds the firmware of one board; scripts/firmware.sh passes the arguments.
# The result is the last stage: only the files for the boot partition.
ARG BASE_IMAGE
FROM ${BASE_IMAGE} AS tools
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      acpica-tools build-essential ca-certificates device-tree-compiler gcc-aarch64-linux-gnu git \
      libssl-dev python3 python3-pyelftools uuid-dev \
 && rm -rf /var/lib/apt/lists/*
COPY builder/fetch.sh /usr/local/bin/fetch

# One stage per source, so that they download at the same time and boards share them
FROM tools AS edk2
ARG EDK2
RUN fetch /src/edk2 "$EDK2" --submodules && make -C /src/edk2/BaseTools -j"$(nproc)"

FROM tools AS platforms
ARG PLATFORMS
RUN fetch /src/edk2-platforms "$PLATFORMS" Platform/RaspberryPi Silicon/Broadcom Silicon/RaspberryPi Drivers Features

FROM tools AS non-osi
ARG NON_OSI
RUN fetch /src/edk2-non-osi "$NON_OSI" Platform/RaspberryPi Silicon/Broadcom

FROM tools AS tfa
ARG TFA TFA_FLAGS TARGET
COPY builder/tfa.sh /usr/local/bin/build-tfa
RUN build-tfa

FROM tools AS boot
ARG BOOT_SOURCE BOOT_FILES DTB_SOURCE DTB_FILES
COPY builder/boot.sh /usr/local/bin/collect-boot
RUN collect-boot
# our own changes to the device tree
# With the option tpm, the node with the label tpm_spi is turned on
ARG DEVICE_TREE_OVERLAY TPM_BUS
COPY builder/devicetree /devicetree
RUN [ -z "$DEVICE_TREE_OVERLAY" ] || { \
      dtbo=/out/overlays/$DEVICE_TREE_OVERLAY.dtbo; \
      dtc -@ -I dts -O dtb -o "$dtbo" "/devicetree/$DEVICE_TREE_OVERLAY.dts" \
      && if [ -n "$TPM_BUS" ]; then fdtput -t s "$dtbo" "$(fdtget "$dtbo" /__symbols__ tpm_spi)" status okay; fi; }
ARG BOARD CONFIG
COPY boards/${BOARD}/config.txt /out/
RUN [ -z "$CONFIG" ] || echo "$CONFIG" >> /out/config.txt

# Not a part of the build: scripts/firmware.sh runs it first, with the custom boot logo
FROM tools AS logo
RUN apt-get update \
 && apt-get install -y --no-install-recommends python3-pil \
 && rm -rf /var/lib/apt/lists/*
COPY builder/logo.py /usr/local/bin/convert-logo
USER nobody
ENTRYPOINT ["convert-logo"]

FROM edk2 AS sources
COPY --from=platforms /src/edk2-platforms /src/edk2-platforms
COPY --from=non-osi /src/edk2-non-osi /src/edk2-non-osi
COPY builder/patches /patches
COPY builder/tpm /src/edk2-platforms/Platform/RaspberryPi/Tpm
COPY builder/network /src/edk2-platforms/Platform/RaspberryPi/Network
COPY builder/devicetree/Rp1Ethernet.c /src/edk2-platforms/Platform/RaspberryPi/Drivers/FdtDxe/
COPY builder/tpm.py /usr/local/bin/add-tpm
COPY builder/ml-dsa.py /usr/local/bin/add-ml-dsa
RUN add-ml-dsa /src/edk2

# Only for the tests: scripts/firmware.sh build-emulator
FROM sources AS emulator-source
COPY builder/emulator.sh /usr/local/bin/build-emulator
FROM emulator-source AS emulator-virt
RUN build-emulator virt
FROM emulator-source AS emulator-versal
RUN build-emulator versal
FROM scratch AS emulator
COPY --from=emulator-virt /out/ /
COPY --from=emulator-versal /out/ /
# the same with the EDK2 of the Raspberry Pi 5
FROM scratch AS emulator-pi5
COPY --from=emulator-virt /out/ /pi5/

FROM sources AS build
COPY --from=tfa /out /src/tfa
# Logo.bmp, or nothing
# hadolint ignore=DL3022
COPY --from=logo-image / /src/logo
ARG SOURCES PLATFORM TARGET EDK2_FLAGS SETTINGS BOOT_ORDER NETWORK_DRIVER VENDOR VERSION TPM_BUS
COPY builder/configure.py /usr/local/bin/configure
COPY builder/edk2.sh /usr/local/bin/build-edk2
RUN build-edk2

# The licences of everything in the firmware ask to pass on their text with it
FROM sources AS licences
COPY --from=boot /linux-sources /linux-sources
COPY --from=tfa /out /src/tfa
# Logo.bmp, or nothing
# hadolint ignore=DL3022
COPY --from=logo-image / /src/logo
COPY LICENSE /LICENSE
COPY builder/licences.sh /usr/local/bin/collect-licences
COPY builder/devicetree/LICENSE-MIT.txt /devicetree/
ARG PLATFORM DEVICE_TREE_OVERLAY
RUN collect-licences

FROM scratch AS files
COPY --from=boot /out/ /
COPY --from=licences /out/ /licences/
COPY --from=build /out/ /

# The private keys never get here: "certs" only has certificates, and boot.img is signed outside the container
FROM tools AS secure
RUN apt-get update \
 && apt-get install -y --no-install-recommends mtools python3-virt-firmware \
 && rm -rf /var/lib/apt/lists/*
COPY --from=files / /files
# hadolint ignore=DL3022
COPY --from=certs / /certs
ARG SECURE_BOOT SIGNED_BOOT
COPY builder/secure.sh /usr/local/bin/secure
RUN secure

FROM scratch
COPY --from=secure /files /files
COPY --from=secure /signed /signed

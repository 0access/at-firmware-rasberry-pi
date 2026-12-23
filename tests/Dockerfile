# check=skip=InvalidDefaultArgInFrom
# Emulator for the tests, with a small EFI program (GRUB) to start from the network
ARG BASE_IMAGE
FROM ${BASE_IMAGE}
RUN apt-get update \
 && apt-get install -y --no-install-recommends qemu-system-arm ipxe-qemu socat grub-common grub-efi-arm64-bin python3-virt-firmware openssl sbsigntool mtools swtpm swtpm-tools gcc libc6-dev \
      device-tree-compiler libfdt-dev \
 && rm -rf /var/lib/apt/lists/*
# DL4006: the pipe only makes 425 fixed characters
# hadolint ignore=SC2016,DL4006
RUN mkdir /tftp \
 && printf 'if [ -n "$net_default_server" ]; then for i in %s; do source (tftp,$net_default_server)/%s$i; done; fi\n' \
      "a ab abc abcd abcde abcdef abcdefg abcdefgh" "$(head -c 425 /dev/zero | tr '\0' x)" > /grub.cfg \
 && printf 'echo "NETBOOT-OK $net_default_mac"\nsleep 600\n' >> /grub.cfg \
 && grub-mkstandalone --disable-shim-lock -O arm64-efi -o /tftp/boot.efi --modules="efinet net tftp echo sleep test configfile" \
      --install-modules="efinet net tftp echo sleep test configfile normal" --locales= --fonts= --themes= boot/grub/grub.cfg=/grub.cfg
COPY netboot-inside.sh /usr/local/bin/netboot
COPY usb-lan.py /usr/local/bin/usb-lan
COPY secureboot-inside.sh /usr/local/bin/secureboot
COPY tpm-inside.sh /usr/local/bin/tpm
COPY sign-inside.sh /usr/local/bin/sign
COPY device-tree-inside.sh /usr/local/bin/device-tree
COPY tpm-replay.py /usr/local/bin/tpm-replay

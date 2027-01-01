#!/usr/bin/env bash
# Build the UEFI firmware of a Raspberry Pi. Needs Docker and zip.
#
#   scripts/firmware.sh list                    the boards
#   scripts/firmware.sh build <board> [debug] [secure-boot] [signed-boot] [tpm] [devicetree]
#                                               make build/<board>/<release|debug>[-<option>...]/:
#                                                 files/         contents of the boot partition (FAT32)
#                                                 <board>-*.zip  the same, as one file
#                                                 firmware.json  version, sources and checksums
#                       secure-boot: UEFI only starts programs that are signed with your key
#                       signed-boot: the boot loader of the Raspberry Pi 4 or 5 can check this firmware; the zip then has
#                                    signed/ (boot.img and its signature) in place of files/
#                       Both need keys: scripts/keys.sh create, or your own CA (docs/secure-boot.md)
#                       tpm: measure everything that starts in a TPM 2.0 chip, such as the one of the Compute Blade
#                            (docs/tpm.md)
#                       devicetree: the system gets a device tree and not ACPI, for Talos on a Compute Module 4
#                                   (docs/netboot.md#device-tree-or-acpi). The Raspberry Pi 5 always gets one
#   scripts/firmware.sh build-emulator          make build/emulator/, the firmware for tests/netboot.sh
#
# CUSTOM_BOOT_LOGO: your own boot logo, a PNG, JPEG or BMP file. It is checked and converted first (docs/boards.md)
# BOOT_ORDER_RPI3, BOOT_ORDER_RPI4, BOOT_ORDER_RPI5: what the board starts from, first to last (docs/netboot.md#order)
# VERSION: the version that the firmware shows; default: from git describe
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

cmd_list() {
  local board
  for board in $(board_names); do load_board "$board"; printf '%-8s %s\n' "$board" "$DESCRIPTION"; done
}

# manifest: firmware.json. The values are pins and checksums, so nothing needs escaping.
manifest() {
  local key sep=''
  printf '{\n  "board": "%s",\n  "version": "%s",\n  "target": "%s",\n  "sources": {' "$BOARD" "$VERSION" "$TARGET"
  for key in "${SOURCES}_EDK2" "${SOURCES}_PLATFORMS" "${SOURCES}_NON_OSI" "${SOURCES}_TFA" RPI_FIRMWARE "$DTB_SOURCE"; do
    [ -n "$(pin "$key")" ] || continue
    [[ $sep != *"\"$key\""* ]] || continue
    printf '%s\n    "%s": "%s"' "${sep:+,}" "$key" "$(pin "$key")"
    sep+="\"$key\""
  done
  printf '\n  },\n  "zip": "%s",\n  "sha256": {\n    "zip": "%s",\n    "RPI_EFI.fd": "%s"\n  }\n}\n' "$ZIP" \
    "$(sha256 "$OUT/$ZIP" | cut -d' ' -f1)" "$(sha256 "$OUT/files/RPI_EFI.fd" | cut -d' ' -f1)"
}

# sign_boot: the signature of boot.img, in the format of rpi-eeprom-digest
sign_boot() {
  local dir=$OUT/signed
  { sha256 "$dir/boot.img" | cut -d' ' -f1
    echo "ts: $(date -u +%s)"
    echo "rsa2048: $(openssl dgst -sha256 -sign "$SIGNED_BOOT_KEY" "$dir/boot.img" | od -An -v -tx1 | tr -d ' \n')"
  } > "$dir/boot.sig"
}

# convert_logo <folder>: check CUSTOM_BOOT_LOGO, and make Logo.bmp of it. It stops before anything is downloaded or removed.
convert_logo() {
  docker build -q --file builder/Dockerfile --target logo -t at-firmware-raspberry-pi-logo \
    --build-arg "BASE_IMAGE=$REGISTRY_DOCKER_IO/$BASE_DEBIAN" . >/dev/null
  docker run --rm -i --network none at-firmware-raspberry-pi-logo < "$CUSTOM_BOOT_LOGO" > "$1/Logo.bmp" ||
    die "the custom boot logo cannot be used, so nothing is built (docs/boards.md)"
}

cmd_build() {
  local flags option certs logo content=files SECURE_BOOT=0 SIGNED_BOOT=0 TPM=0 DEVICE_TREE=0 CONFIG='' tpm_bus=''
  [ $# -ge 1 ] || usage
  load_board "$1"; shift
  valid_boot_order || die ".env: BOOT_ORDER_$(tr 'a-z-' 'A-Z_' <<< "$BOARD") has to be a list of network, sd, usb and nvme, each at most once"
  TARGET=RELEASE flags=$EDK2_FLAGS
  for option in "$@"; do
    case $option in
      release) ;;
      debug) TARGET=DEBUG flags+=" $EDK2_FLAGS_DEBUG" ;;
      secure-boot) SECURE_BOOT=1 flags+=" -D SECURE_BOOT_ENABLE=TRUE" ;;
      signed-boot) SIGNED_BOOT=1 content=signed ;;
      # the code that measures what starts is a part of Secure Boot. Without keys that does not stop anything.
      tpm) TPM=1 flags+=" -D SECURE_BOOT_ENABLE=TRUE" ;;
      devicetree) DEVICE_TREE=1 ;;
      *) die "unknown option '$option' (debug, secure-boot, signed-boot, tpm, devicetree)" ;;
    esac
  done
  [ "$SIGNED_BOOT" = 0 ] || [ "$BOARD" != rpi3 ] || die "rpi3: its boot loader cannot check a signature"
  [ "$DEVICE_TREE" = 0 ] || device_tree_only
  if [ "$TPM" = 1 ]; then
    [ -n "$TPM_OVERLAY" ] || die "$BOARD: there is no TPM driver for this board"
    BOOT_FILES+=" $TPM_OVERLAY"
    CONFIG=dtoverlay=$(basename "$TPM_OVERLAY" .dtbo)
    tpm_bus=$TPM_BUS
    # Linux only finds a TPM on the SPI bus with a device tree, not with ACPI
    device_tree_only
  fi
  certs=$(mktemp -d)   # only certificates, never the private keys
  [ "$SECURE_BOOT$SIGNED_BOOT" = 00 ] || require openssl
  [ "$SECURE_BOOT" = 0 ] || secure_boot_certs "$certs"
  if [ "$SIGNED_BOOT" = 1 ]; then
    [ -f "$SIGNED_BOOT_KEY" ] || die "SIGNED_BOOT_KEY: there is no file $SIGNED_BOOT_KEY (scripts/keys.sh create)"
    openssl rsa -in "$SIGNED_BOOT_KEY" -pubout -out "$certs/boot.pub" 2>/dev/null || die "SIGNED_BOOT_KEY: not an RSA private key"
    grep -q '(2048 bit)' <<< "$(openssl rsa -pubin -in "$certs/boot.pub" -noout -text)" || die "SIGNED_BOOT_KEY: needs 2048 bits"
  fi
  require docker zip
  [ -z "${LOGO:-}" ] || die "LOGO has another name now: CUSTOM_BOOT_LOGO"
  [ -z "$CUSTOM_BOOT_LOGO" ] || [ -f "$CUSTOM_BOOT_LOGO" ] || die "CUSTOM_BOOT_LOGO: there is no file $CUSTOM_BOOT_LOGO"
  VERSION=${VERSION:-$(git describe --tags --always --dirty 2>/dev/null || echo dev)}
  [[ $VERSION =~ ^[A-Za-z0-9._-]+$ ]] || die "VERSION: only letters, digits and . _ -"
  # it goes into a C string, through the command line of edk2
  [[ $FIRMWARE_VENDOR =~ ^[A-Za-z0-9@:/._-]+$ ]] || die "FIRMWARE_VENDOR: only letters, digits and @ : / . _ -"
  OUT=$(tr '[:upper:]' '[:lower:]' <<< "$TARGET")
  [ "$SECURE_BOOT" = 0 ] || OUT+=-secure-boot
  [ "$SIGNED_BOOT" = 0 ] || OUT+=-signed-boot
  [ "$TPM" = 0 ] || OUT+=-tpm
  [ "$DEVICE_TREE" = 0 ] || OUT+=-devicetree
  ZIP=$BOARD-uefi-$VERSION${OUT#release}.zip
  ZIP=${ZIP/-uefi-${VERSION}debug/-uefi-$VERSION-debug}
  OUT=build/$BOARD/$OUT
  logo=$(mktemp -d)
  [ -z "$CUSTOM_BOOT_LOGO" ] || convert_logo "$logo"
  rm -rf "$OUT"
  mkdir -p "$OUT"
  docker buildx build --file builder/Dockerfile --output "type=local,dest=$OUT" \
    --build-context "certs=$certs" --build-context "logo-image=$logo" \
    --build-arg "SECURE_BOOT=$SECURE_BOOT" --build-arg "SIGNED_BOOT=$SIGNED_BOOT" \
    --build-arg "TPM_BUS=$tpm_bus" --build-arg "CONFIG=$CONFIG" \
    --build-arg "BASE_IMAGE=$REGISTRY_DOCKER_IO/$BASE_DEBIAN" \
    --build-arg "BOARD=$BOARD" --build-arg "PLATFORM=$PLATFORM" --build-arg "TARGET=$TARGET" \
    --build-arg "VENDOR=$FIRMWARE_VENDOR" --build-arg "VERSION=$VERSION" --build-arg "EDK2_FLAGS=$flags" \
    --build-arg "SETTINGS=$SETTINGS" --build-arg "BOOT_ORDER=$BOOT_ORDER" --build-arg "NETWORK_DRIVER=$NETWORK_DRIVER" --build-arg "SOURCES=$SOURCES" \
    --build-arg "EDK2=$(pin "${SOURCES}_EDK2")" --build-arg "PLATFORMS=$(pin "${SOURCES}_PLATFORMS")" \
    --build-arg "NON_OSI=$(pin "${SOURCES}_NON_OSI")" \
    --build-arg "TFA=$(pin "${SOURCES}_TFA")" --build-arg "TFA_FLAGS=$TFA_FLAGS" \
    --build-arg "BOOT_SOURCE=$RPI_FIRMWARE" --build-arg "BOOT_FILES=$BOOT_FILES" \
    --build-arg "DTB_SOURCE=$(pin "$DTB_SOURCE")" --build-arg "DTB_FILES=$DTB_FILES" \
    --build-arg "DEVICE_TREE_OVERLAY=$DEVICE_TREE_OVERLAY" \
    .
  [ "$SIGNED_BOOT" = 0 ] || cp "$certs/boot.pub" "$OUT/"
  rm -rf "$certs" "$logo"
  if [ "$SIGNED_BOOT" = 1 ]; then sign_boot; else rmdir "$OUT/signed"; fi
  (cd "$OUT/$content" && zip -qrX "../$ZIP" .)
  manifest > "$OUT/firmware.json"
  ok "$OUT/$ZIP"
}

cmd_build_emulator() {
  local prefix target
  require docker
  rm -rf build/emulator
  for prefix in MAINLINE PI5; do
    target=emulator; [ "$prefix" = MAINLINE ] || target=emulator-pi5
    docker buildx build --file builder/Dockerfile --target "$target" --output type=local,dest=build/emulator \
      --build-arg "BASE_IMAGE=$REGISTRY_DOCKER_IO/$BASE_DEBIAN" --build-arg "SOURCES=$prefix" \
      --build-arg "EDK2=$(pin "${prefix}_EDK2")" --build-arg "PLATFORMS=$(pin "${prefix}_PLATFORMS")" \
      --build-arg "NON_OSI=$(pin "${prefix}_NON_OSI")" .
  done
  ok build/emulator
}

case ${1:-} in
  list) cmd_list ;;
  build) shift; cmd_build "$@" ;;
  build-emulator) cmd_build_emulator ;;
  -h|--help|help) usage 0 ;;
  *) usage ;;
esac

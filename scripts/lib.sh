# shellcheck shell=bash
# Shared helpers. Source it: . "$(dirname "$0")/../scripts/lib.sh"
# shellcheck disable=SC2034  # variables are used by the scripts that source this file
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$ROOT"

ok()  { printf 'OK    %s\n' "$*"; }
die() { printf 'ERROR %s\n' "$*" >&2; exit 1; }

# usage: print the comment block at the top of the calling script
usage() { awk 'NR > 1 && !/^#/ { exit } NR > 1 && !/^# shellcheck/ { sub(/^# ?/, ""); print }' "$0"; exit "${1:-1}"; }

require() {
  local t
  for t in "$@"; do command -v "$t" >/dev/null || die "missing tool: $t"; done
}

sha256() { if command -v sha256sum >/dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }

# load_env <file>: export KEY=value lines. Variables that are already set win. The file is read, not
# executed, so a value can contain any character.
load_env() {
  local line key value
  [ -f "$1" ] || return 0
  while IFS= read -r line || [ -n "$line" ]; do
    line=${line%$'\r'}
    [[ $line =~ ^[[:space:]]*(#|$) ]] && continue
    [[ $line =~ ^([A-Za-z_][A-Za-z0-9_]*)=(.*)$ ]] || die "$1: not a KEY=value line: ${line%%=*}"
    key=${BASH_REMATCH[1]} value=${BASH_REMATCH[2]}
    if [[ $value =~ ^\"(.*)\"$ || $value =~ ^\'(.*)\'$ ]]; then value=${BASH_REMATCH[1]}; fi
    [ -n "${!key+x}" ] || export "$key=$value"
  done < "$1"
}
load_env .env
load_env versions.env
load_env .env.example   # the defaults

board_names() { find boards -mindepth 2 -maxdepth 2 -name board.env | cut -d/ -f2 | sort; }

# load_board <name>: the settings of boards/<name>/board.env, and only those. BOOT_ORDER comes from BOOT_ORDER_<NAME> in .env
load_board() {
  local key
  [[ $1 =~ ^[a-z0-9-]+$ && -f boards/$1/board.env ]] || die "unknown board '$1' ($(board_names | xargs))"
  for key in DESCRIPTION SOURCES PLATFORM TFA_FLAGS EDK2_FLAGS EDK2_FLAGS_DEBUG BOOT_FILES DTB_FILES DTB_SOURCE SETTINGS NETWORK_DRIVER DEVICE_TREE_OVERLAY TPM_OVERLAY TPM_BUS; do unset "$key"; done
  load_env "boards/$1/board.env"
  BOARD=$1
  : "${DTB_SOURCE:=RPI_FIRMWARE}" "${TFA_FLAGS:=}" "${EDK2_FLAGS_DEBUG:=}" "${SETTINGS:=}" "${NETWORK_DRIVER:=}" "${DEVICE_TREE_OVERLAY:=}" "${TPM_OVERLAY:=}" "${TPM_BUS:=Spi}"
  key=BOOT_ORDER_$(tr 'a-z-' 'A-Z_' <<< "$BOARD")
  BOOT_ORDER=${!key:-}
}

# valid_boot_order: BOOT_ORDER has one or more of the devices that the firmware knows, each of them once
valid_boot_order() {
  local device seen=' '
  for device in $BOOT_ORDER; do
    [[ ' network sd usb nvme ' == *" $device "* && $seen != *" $device "* ]] || return 1
    seen+="$device "
  done
  [ "$seen" != ' ' ]
}

# device_tree_only: the system gets a device tree and not ACPI (SystemTableMode=2), for the options devicetree and tpm
device_tree_only() {
  [[ " $SETTINGS " =~ \ SystemTableMode=[0-9]+\  ]] || die "$BOARD: always gives the system a device tree; there is no SystemTableMode"
  SETTINGS=$(sed -E 's/(^| )SystemTableMode=[0-9]+/\1SystemTableMode=2/' <<< "$SETTINGS")
}

# pin <key>: the value in versions.env, or nothing
pin() { printf '%s' "${!1:-}"; }

# split_certs <file> <prefix>: write every certificate in a PEM or DER file to <prefix>1.crt, <prefix>2.crt, ...
# Only certificates: a private key in the same file stays behind. The keys are RSA, ECDSA with one of three curves, or ML-DSA-87
# (post-quantum) for a CA: EDK2 does not have ML-DSA-44 and 65. OpenSSL before 3.5 and the one of macOS show that as a number.
split_certs() {
  local cert text keys='Public Key Algorithm: (rsaEncryption|ML-DSA-87|2\.16\.840\.1\.101\.3\.4\.3\.19)$|ASN1 OID: (prime256v1|secp384r1|secp521r1)$'
  [ -f "$1" ] || die "$1: no such file (scripts/keys.sh create, or your own: docs/secure-boot.md)"
  if grep -q -- '-----BEGIN' "$1"; then
    awk -v "prefix=$2" '/^-----BEGIN CERTIFICATE-----/ { n++; out = prefix n ".crt" } out { sub(/\r$/, ""); print > out }
      /^-----END CERTIFICATE-----/ { close(out); out = "" }' "$1"
  else openssl x509 -inform DER -in "$1" -out "${2}1.crt" 2>/dev/null || rm -f "${2}1.crt"; fi
  [ -f "${2}1.crt" ] || die "$1: there is no certificate in it"
  for cert in "$2"*.crt; do
    text=$(openssl x509 -in "$cert" -noout -text 2>/dev/null) || die "$1: has a certificate that is not valid"
    grep -qE "$keys" <<< "$text" || die "$1: UEFI needs certificates with RSA, ECDSA P-256, P-384 or P-521, or ML-DSA-87 for a CA"
  done
}

# secure_boot_certs <folder>: the certificates for the firmware, as PK-*.crt, KEK-*.crt and db-*.crt
secure_boot_certs() {
  local name file files n size cert
  for name in PK KEK DB; do
    file=SECURE_BOOT_$name n=0
    read -ra files <<< "${!file}"
    [ ${#files[@]} -gt 0 ] || die "$file is empty"
    for file in "${files[@]}"; do n=$((n + 1)); split_certs "$file" "$1/${name/DB/db}-$n-"; done
    # the firmware has a limit of 10 KB for each list (PcdMaxAuthVariableSize)
    size=0
    for cert in "$1/${name/DB/db}"-*.crt; do size=$((size + 44 + $(openssl x509 -in "$cert" -outform DER | wc -c))); done
    [ "$size" -le 10000 ] || die "SECURE_BOOT_$name: the certificates are $size bytes, and only 10000 fit"
  done
  [ "$(find "$1" -name 'PK-*' | wc -l)" -eq 1 ] || die "SECURE_BOOT_PK: needs exactly one certificate"
}

# test_image: build the image with the emulator, for the tests
TEST_IMAGE=at-firmware-raspberry-pi-test
test_image() { docker build -q -t "$TEST_IMAGE" --build-arg "BASE_IMAGE=$REGISTRY_DOCKER_IO/$BASE_DEBIAN" tests >/dev/null; }

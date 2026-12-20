#!/usr/bin/env bash
# The keys for Secure Boot and signed boot (docs/secure-boot.md). They are in keys/, which is not in Git.
#
#   scripts/keys.sh create [type]        make keys/: PK, KEK and db for Secure Boot, boot for signed boot. The type of the first
#                                        three: rsa (2048 bits, default), or ECDSA: p256, p384 or p521
#   scripts/keys.sh sign <in> <out>      sign an EFI program, so that Secure Boot starts it
#
# To use your own CA and certificates in place of these, change the paths in .env.
#
# Keep a copy of keys/ in a safe place: who has the private keys can sign programs, and without them you cannot.
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

cmd_create() {
  local name curve hash=sha256
  case ${1:-rsa} in
    rsa) curve='' ;;
    p256) curve=prime256v1 ;;
    p384) curve=secp384r1 hash=sha384 ;;
    p521) curve=secp521r1 hash=sha512 ;;
    *) usage ;;
  esac
  require openssl
  [ ! -e keys ] || die "keys/ exists already; move it away first if you really want new keys"
  umask 077
  mkdir keys
  for name in PK KEK db; do
    if [ -z "$curve" ]; then openssl genrsa -out "keys/$name.key" 2048 2>/dev/null
    else openssl ecparam -name "$curve" -genkey -noout -out "keys/$name.key"; fi
    openssl req -x509 -new -key "keys/$name.key" "-$hash" -days 7300 -subj "/CN=$FIRMWARE_VENDOR $name" \
      -out "keys/$name.crt" 2>/dev/null || die "openssl could not make $name"
  done
  # the boot loader of the Raspberry Pi only takes RSA with 2048 bits
  openssl genrsa -out keys/boot.key 2048 2>/dev/null
  openssl rsa -in keys/boot.key -pubout -out keys/boot.pub 2>/dev/null
  ok "keys/ (keep a copy in a safe place)"
}

cmd_sign() {
  local dir
  [ $# = 2 ] || usage
  [ -f "$1" ] || die "$1: no such file"
  [ -f "$SIGNING_KEY" ] || die "SIGNING_KEY: there is no file $SIGNING_KEY (scripts/keys.sh create, or your own: docs/secure-boot.md)"
  require docker openssl
  dir=$(mktemp -d)
  split_certs "$SIGNING_CERT" "$dir/sign-"
  secure_boot_certs "$dir"
  test_image
  # The private key goes through a pipe and is never in a file outside keys/. openssl asks for its passphrase, if it has one.
  { openssl pkey -in "$SIGNING_KEY" 2>/dev/null | base64 | tr -d '\n'; echo
    COPYFILE_DISABLE=1 tar --no-xattrs -C "$dir" -cf - . | base64 | tr -d '\n'; echo
    cat "$1"
  } | docker run --rm -i --network none "$TEST_IMAGE" sign > "$2" || { rm -rf "$2" "$dir"; die "$1: not signed"; }
  rm -rf "$dir"
  ok "$2"
}

case ${1:-} in
  create) shift; cmd_create "$@" ;;
  sign) shift; cmd_sign "$@" ;;
  -h|--help|help) usage 0 ;;
  *) usage ;;
esac

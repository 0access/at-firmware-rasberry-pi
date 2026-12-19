#!/bin/bash
# Build TF-A (the code that runs before UEFI) into /out. Without TFA the board uses the binary in edk2-non-osi.
set -euo pipefail
mkdir -p /out
[ -n "$TFA" ] || exit 0
fetch /src/tfa "$TFA"
debug=0; [ "$TARGET" = RELEASE ] || debug=1
read -ra flags <<< "$TFA_FLAGS"
make -C /src/tfa -j"$(nproc)" CROSS_COMPILE=aarch64-linux-gnu- DEBUG=$debug "${flags[@]}" bl31
cp /src/tfa/build/*/"${TARGET,,}"/bl31.bin /src/tfa/docs/license.rst /out/

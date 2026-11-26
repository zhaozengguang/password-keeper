#!/usr/bin/env bash
# Fetch and build the pinned vendor dependencies for the STM32F4 firmware.
#
#   bash tools/vendor.sh [vendor-dir]
#
# Override pins with ATCA_REF / TINYUSB_REF / CMSIS5_REF / CMSISF4_REF.
# Requires: git, cmake, arm-none-eabi-gcc (or set CROSS_COMPILE).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PREFIX="${1:-$ROOT/vendor}"
TOOLCHAIN="$ROOT/cmake/toolchain-arm-none-eabi.cmake"
mkdir -p "$PREFIX"
PREFIX="$(cd "$PREFIX" && pwd)"

CROSS="${CROSS_COMPILE:-arm-none-eabi-}"
CROSS_CMAKE="$TOOLCHAIN"
export CC="${CROSS}gcc"

ATCA_URL="${ATCA_URL:-https://github.com/MicrochipTech/cryptoauthlib.git}"
ATCA_REF="${ATCA_REF:-v3.4.3}"
TINYUSB_URL="${TINYUSB_URL:-https://github.com/hathach/tinyusb.git}"
TINYUSB_REF="${TINYUSB_REF:-0.16.0}"
CMSIS5_URL="${CMSIS5_URL:-https://gitee.com/mirrors/CMSIS_5}"
CMSIS5_REF="${CMSIS5_REF:-5.9.0}"
CMSISF4_URL="${CMSISF4_URL:-https://gitee.com/mirrors_STMicroelectronics/cmsis-device-f4}"
CMSISF4_REF="${CMSISF4_REF:-v2.6.0}"

fetch() {
    local url="$1" ref="$2" dir="$3"
    if [ ! -d "$dir/.git" ]; then
        echo "==> cloning $url ($ref)"
        git clone --quiet "$url" "$dir"
    else
        echo "==> updating $dir"
        git -C "$dir" fetch --quiet --tags origin || true
    fi
    if ! git -C "$dir" checkout --quiet "$ref" 2>/dev/null; then
        echo "warning: ref '$ref' not found in $dir; using default branch" >&2
    fi
}

mkdir -p "$PREFIX/lib" "$PREFIX/build"
fetch "$ATCA_URL"     "$ATCA_REF"     "$PREFIX/cryptoauthlib"
fetch "$TINYUSB_URL"  "$TINYUSB_REF"  "$PREFIX/tinyusb"
fetch "$CMSIS5_URL"   "$CMSIS5_REF"   "$PREFIX/CMSIS_5"
fetch "$CMSISF4_URL"  "$CMSISF4_REF"  "$PREFIX/cmsis-device-f4"

echo "==> building CryptoAuthLib"
cmake -S "$PREFIX/cryptoauthlib" -B "$PREFIX/build/atca" \
    -DCMAKE_TOOLCHAIN_FILE="$CROSS_CMAKE" \
    -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DATCA_HAL_I2C=ON -DATCA_ATECC608_SUPPORT=ON -DATCA_NO_HEAP=ON \
    -DATCA_USE_ATCAB_FUNCTIONS=ON >/dev/null
cmake --build "$PREFIX/build/atca" --parallel
find "$PREFIX/build/atca" -name 'libcryptoauthlib.a' -exec cp {} "$PREFIX/lib/" \;

echo "==> building TinyUSB device stack"
cmake -S "$PREFIX/tinyusb" -B "$PREFIX/build/tinyusb" \
    -DCMAKE_TOOLCHAIN_FILE="$CROSS_CMAKE" \
    -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DCMAKE_C_FLAGS="-DCFG_TUSB_MCU=OPT_MCU_STM32F4 -DCFG_TUSB_OS=OPT_OS_NONE" >/dev/null
cmake --build "$PREFIX/build/tinyusb" --target tinyusb --parallel || \
    cmake --build "$PREFIX/build/tinyusb" --parallel
find "$PREFIX/build/tinyusb" -name 'libtinyusb.a' -exec cp {} "$PREFIX/lib/" \;

for lib in libcryptoauthlib.a libtinyusb.a; do
    if [ ! -f "$PREFIX/lib/$lib" ]; then
        echo "error: $lib was not produced" >&2
        exit 1
    fi
done

echo "Done. Configure with:"
echo "  cmake --preset firmware -DPK_VENDOR_DIR=$PREFIX"

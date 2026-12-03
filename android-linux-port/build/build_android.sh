#!/bin/sh
# ============================================================================
# granny-fixes: Granny 2.9.12 static library for Android arm64-v8a,
# from a Linux or macOS host.
#
#   ./build_android.sh <granny source folder> [output folder]
#
# Needs cmake and ANDROID_NDK_ROOT (or NDKROOT) set to the Android NDK;
# uses ninja if available. Default output: _build/android-arm64/lib
# ============================================================================
set -e
if [ -z "$1" ]; then
    echo "Usage: $0 <granny source folder> [output folder]" >&2
    exit 1
fi
NDK="${ANDROID_NDK_ROOT:-$NDKROOT}"
if [ -z "$NDK" ] || [ ! -f "$NDK/build/cmake/android.toolchain.cmake" ]; then
    echo "ERROR: set ANDROID_NDK_ROOT (or NDKROOT) to the Android NDK." >&2
    exit 1
fi
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$(cd "$1" && pwd)
BUILD_DIR="$HERE/_build/android-arm64"
OUT="${2:-$BUILD_DIR/lib}"
case "$OUT" in /*) ;; *) OUT="$(pwd)/$OUT" ;; esac

GEN=""
command -v ninja >/dev/null 2>&1 && GEN="-G Ninja"

cmake -S "$HERE" -B "$BUILD_DIR" $GEN -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_shared \
    -DGRANNY_SOURCE_DIR="$SRC" -DGRANNY_OUTPUT_DIR="$OUT"
cmake --build "$BUILD_DIR" --parallel
echo
echo "Library: $OUT/libgranny2_static_arm64.a"

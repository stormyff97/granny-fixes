#!/bin/sh
# ============================================================================
# granny-fixes: Granny 2.9.12 static library for Linux x86-64.
#
#   ./build_linux.sh <granny source folder> [output folder]
#
# Needs cmake and a C/C++ compiler (GCC or clang); uses ninja if available.
# Default output: _build/linux-x64/lib
# ============================================================================
set -e
if [ -z "$1" ]; then
    echo "Usage: $0 <granny source folder> [output folder]" >&2
    exit 1
fi
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$(cd "$1" && pwd)
BUILD_DIR="$HERE/_build/linux-x64"
OUT="${2:-$BUILD_DIR/lib}"
case "$OUT" in /*) ;; *) OUT="$(pwd)/$OUT" ;; esac

GEN=""
command -v ninja >/dev/null 2>&1 && GEN="-G Ninja"

cmake -S "$HERE" -B "$BUILD_DIR" $GEN -DCMAKE_BUILD_TYPE=Release \
    -DGRANNY_SOURCE_DIR="$SRC" -DGRANNY_OUTPUT_DIR="$OUT"
cmake --build "$BUILD_DIR" --parallel
echo
echo "Library: $OUT/libgranny2_static_linux_x64.a"

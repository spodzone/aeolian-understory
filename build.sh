#!/bin/sh
# One-command build for Aeolian Understory.
# Usage: ./build.sh [Debug|Release]   (default: Debug)
set -eu

cd "$(dirname "$0")"

CONFIG=${1:-Debug}
BUILD_DIR=build

# The build directory is single-generator. Reuse it only if it is a Ninja cache,
# otherwise wipe it: mixing generators fails with "generator does not match".
if [ -f "$BUILD_DIR/CMakeCache.txt" ]; then
    if ! grep -q '^CMAKE_GENERATOR:INTERNAL=Ninja$' "$BUILD_DIR/CMakeCache.txt"; then
        echo "Removing $BUILD_DIR (different generator)..."
        rm -rf "$BUILD_DIR"
    fi
fi

cmake -GNinja \
    -DCMAKE_BUILD_TYPE="$CONFIG" \
    -DSMTG_DISABLE_CODE_SIGNING=ON \
    -S . -B "$BUILD_DIR"

cmake --build "$BUILD_DIR"

BUNDLE="$(pwd)/$BUILD_DIR/VST3/$CONFIG/AeolianUnderstory.vst3"
echo
echo "Built: $BUNDLE"
echo "Linked: $HOME/Library/Audio/Plug-Ins/VST3/AeolianUnderstory.vst3"

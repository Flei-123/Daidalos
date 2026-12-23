#!/usr/bin/env bash
# Builds tools/model_shot.cpp against the archives ./build.sh produced.
#
#   tools/build_model_shot.sh            -> build/model_shot
#   DAI_LIBS=/path/to/build tools/build_model_shot.sh   (archives from elsewhere)
set -euo pipefail
cd "$(dirname "$0")/.."

LIBDIR=${DAI_LIBS:-build}
if [ ! -f "$LIBDIR/libdaidalos_model.a" ] && [ ! -f build/libdaidalos_model.a ]; then
    echo "model_shot: build/libdaidalos_model.a missing - run ./build.sh first"
    exit 1
fi
AULOS=${AULOS:-$PWD/../aulos}
TALOS=${TALOS:-$PWD/../talos}
EXTRA=""
[ -f "$TALOS/build/libtalos.a" ] && EXTRA="$EXTRA $TALOS/build/libtalos.a"
[ -f "$AULOS/build/libaulos.a" ] && EXTRA="$EXTRA $AULOS/build/libaulos.a"
[ -f /usr/include/X11/Xlib.h ] && EXTRA="$EXTRA -lX11"

mkdir -p build
# shellcheck disable=SC2086
g++ -std=c++17 -O2 -fno-rtti -fno-exceptions -pthread -Iinclude tools/model_shot.cpp \
    build/libdaidalos_model.a "$LIBDIR/libdaidalos_vk.a" "$LIBDIR/libdaidalos.a" "$LIBDIR/libdaidalos_vk.a" \
    $EXTRA -lvulkan -lpthread -lm -ldl -o build/model_shot

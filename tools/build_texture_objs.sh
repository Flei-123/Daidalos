#!/usr/bin/env bash
# The texture baker (src/daitex) and the GPU formats (src/gputex), shared by the
# renderer's and the modelling core's archive. Called by build.sh; CXX, FLAGS and
# ARCH come from there.
#
#   tools/build_texture_objs.sh      -> build/textures/*.o
set -euo pipefail
cd "$(dirname "$0")/.."

CXX=${CXX:-g++}
FLAGS=${FLAGS:--std=c++17 -O3 -fno-rtti -fno-exceptions -pthread -Wall -Wno-unused-parameter}
ARCH=${ARCH:-}
OUT=build/textures
rm -rf "$OUT"
mkdir -p "$OUT"

. tools/parallel.sh

for f in src/daitex/*.cpp; do
    # No fused multiply-add: a graph bakes to the same bits on every machine.
    # shellcheck disable=SC2086
    J $CXX $FLAGS $ARCH -ffp-contract=off -Iinclude -Isrc -c "$f" -o "$OUT/daitex_$(basename "$f" .cpp).o"
done
for f in src/gputex/*.cpp; do
    # shellcheck disable=SC2086
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c "$f" -o "$OUT/gputex_$(basename "$f" .cpp).o"
done
Jwait

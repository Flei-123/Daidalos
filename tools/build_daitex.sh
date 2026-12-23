#!/usr/bin/env bash
# The texture baker's objects, shared by the renderer's and the modelling
# core's archive. Called by build.sh; CXX, FLAGS and ARCH come from there.
#
#   tools/build_daitex.sh      -> build/daitex/daitex_*.o
set -euo pipefail
cd "$(dirname "$0")/.."

CXX=${CXX:-g++}
FLAGS=${FLAGS:--std=c++17 -O3 -fno-rtti -fno-exceptions -pthread -Wall -Wno-unused-parameter}
ARCH=${ARCH:-}
OUT=build/daitex
rm -rf "$OUT"
mkdir -p "$OUT"

. tools/parallel.sh

for f in src/daitex/*.cpp; do
    # No fused multiply-add: a graph bakes to the same bits on every machine.
    # shellcheck disable=SC2086
    J $CXX $FLAGS $ARCH -ffp-contract=off -Iinclude -Isrc -c "$f" -o "$OUT/daitex_$(basename "$f" .cpp).o"
done
Jwait

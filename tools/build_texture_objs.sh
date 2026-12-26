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
. tools/sources.sh
OBJ_DIR=$OUT
OBJS=""

# No fused multiply-add: a graph bakes to the same bits on every machine.
compile daitex -ffp-contract=off
compile gputex
Jwait

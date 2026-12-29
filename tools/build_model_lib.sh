#!/usr/bin/env bash
# The modelling core as its own archive: recipe -> mesh -> textures -> glTF, the
# import of free assets (src/assetlib) and the light baker.
# No renderer, no editor. Called by build.sh after build_texture_objs.sh; CXX and
# FLAGS come from there.
#
#   tools/build_model_lib.sh      -> build/libdaidalos_model.a
set -euo pipefail
cd "$(dirname "$0")/.."

CXX=${CXX:-g++}
FLAGS=${FLAGS:--std=c++17 -O3 -fno-rtti -fno-exceptions -pthread -Wall -Wno-unused-parameter}
ARCH=${ARCH:-}
# xatlas single threaded: its task scheduler would make chart order, and with it
# the output bytes, depend on timing.
THIRD="-Ithirdparty/meshoptimizer -Ithirdparty/xatlas -D XA_MULTITHREADED=0"
OUT=build/model
rm -rf "$OUT" build/libdaidalos_model.a
mkdir -p "$OUT"

. tools/parallel.sh
. tools/sources.sh
OBJ_DIR=$OUT
OBJS=""

for group in modelling human motion assetlib material media json_write zip hdr font; do compile $group $THIRD; done
compile modelling_vendor -w $THIRD
# No fused multiply-add: the same scene has to give the same light everywhere.
for group in light light_bake; do compile $group -ffp-contract=off; done
Jwait
ar rcs build/libdaidalos_model.a "$OUT"/*.o build/textures/*.o

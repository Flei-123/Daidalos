#!/usr/bin/env bash
# The modelling core as its own archive: recipe -> mesh -> textures -> glTF, and
# the import of free assets (src/assetlib), the light baker.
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

for f in src/modelling/*.cpp src/assetlib/*.cpp src/dai_http.cpp src/dai_zip.cpp src/dai_hdr.cpp \
         src/dai_material.cpp src/dai_json_write.cpp src/dai_gltf_write.cpp src/dai_gltf_geom.cpp src/dai_json.cpp \
         src/dai_image.cpp src/dai_deflate.cpp src/dai_inflate.cpp src/dai_jpeg.cpp; do
    # shellcheck disable=SC2086
    J $CXX $FLAGS $ARCH -Iinclude -Isrc $THIRD -c "$f" -o "$OUT/$(basename "$f" .cpp).o"
done
# No fused multiply-add: the same scene has to give the same light everywhere.
for f in src/light/*.cpp src/light/bake/*.cpp; do
    # shellcheck disable=SC2086
    J $CXX $FLAGS $ARCH -ffp-contract=off -Iinclude -Isrc -c "$f" -o "$OUT/light_$(basename "$f" .cpp).o"
done
for f in thirdparty/meshoptimizer/*.cpp thirdparty/xatlas/*.cpp; do
    # shellcheck disable=SC2086
    J $CXX $FLAGS $ARCH -w $THIRD -c "$f" -o "$OUT/$(basename "$f" .cpp).o"
done
Jwait
ar rcs build/libdaidalos_model.a "$OUT"/*.o build/textures/*.o

#!/usr/bin/env bash
# The unchanged renderer on src/webgpu/, as a page: one program with a main() that draws.
#
#   tools/web/build_renderer.sh <program.cpp> <out-name>     -> build/web/render/<out-name>.js
#
# Needs tools/build_shaders.sh and emsdk (EMSDK or em++ on PATH).
set -euo pipefail
cd "$(dirname "$0")/../.."

program=$1 name=$2
if ! command -v em++ >/dev/null 2>&1; then
    # shellcheck disable=SC1091
    source "${EMSDK:?set EMSDK to your emsdk directory}/emsdk_env.sh" >/dev/null 2>&1
fi

OUT=build/web/render
OBJ_DIR=$OUT/obj
mkdir -p "$OBJ_DIR" "$OUT/include"
# only the Vulkan headers of the system, never the rest of /usr/include
ln -sfn /usr/include/vulkan "$OUT/include/vulkan"
ln -sfn /usr/include/vk_video "$OUT/include/vk_video"

# .units.spv asks ray hardware, which no browser offers
rm -rf "$OUT/wgsl" "$OUT/shaders"
mkdir -p "$OUT/shaders"
binaries=()
for f in shaders/*.spv; do [[ $f == *.units.spv ]] || binaries+=("$f"); done
python3 tools/web/shaders/to_wgsl.py "${binaries[@]}" "$OUT/wgsl"
for f in "$OUT"/wgsl/*.wgsl; do cp "$f" "$OUT/shaders/$(basename "$f" .wgsl).spv"; done
python3 tools/embed_shaders.py "$OUT/shaders" "$OUT/dai_shaders_embed.cpp"

FLAGS="-std=c++17 -O2 -fno-rtti -fno-exceptions -isystem $OUT/include --use-port=emdawnwebgpu"
CXX=em++
ARCH=""
OBJS=""
. tools/parallel.sh
. tools/sources.sh
for group in sim document particles render webgpu gputex media model_view hdr; do compile $group; done
J $CXX $FLAGS -Iinclude -Isrc -c "$OUT/dai_shaders_embed.cpp" -o "$OBJ_DIR/shaders_embed.o"
J $CXX $FLAGS -Iinclude -Isrc -c "$program" -o "$OBJ_DIR/program_$name.o"
Jwait

em++ -O2 --use-port=emdawnwebgpu -sJSPI -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB -sENVIRONMENT=web \
     -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORTED_RUNTIME_METHODS=FS,callMain -sINVOKE_RUN=0 -sFORCE_FILESYSTEM=1 \
     $OBJS "$OBJ_DIR/shaders_embed.o" "$OBJ_DIR/program_$name.o" -o "$OUT/$name.js"
echo "-- ok: $OUT/$name.js"

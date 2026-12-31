#!/usr/bin/env bash
# The unchanged renderer on src/webgpu/, for a page: programs with a main() that draw.
#
#   tools/web/build_renderer.sh <program.cpp>...     -> build/web/render/<program>.js
#
# Needs tools/build_shaders.sh and emsdk (EMSDK or em++ on PATH).
set -euo pipefail
cd "$(dirname "$0")/../.."

programs=("$@")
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
# src before src/game, as in the native build: both have a figure/ folder
FLAGS="$FLAGS -Iinclude -Isrc -Isrc/game -Isrc/film -Ithirdparty/meshoptimizer -Ithirdparty/xatlas"
# hundreds of files that rarely change between two runs
if command -v ccache >/dev/null 2>&1; then export EM_COMPILER_WRAPPER=ccache; fi
CXX=em++
ARCH=""
OBJS=""
. tools/parallel.sh
. tools/sources.sh
# Everything the engine's own render tests reach for goes into one archive; a program links
# only what it uses. No physics library and no sound yet.
for group in sim audio; do compile $group -DDAI_NO_TALOS -DDAI_NO_AUDIO; done
for group in document particles material render webgpu gputex media model_view hdr font ui daitex modelling \
             modelling_vendor human motion light light_bake zip nav json_write net game editor; do
    compile $group
done
J $CXX $FLAGS -Iinclude -Isrc -c "$OUT/dai_shaders_embed.cpp" -o "$OBJ_DIR/shaders_embed.o"
for program in "${programs[@]}"; do
    J $CXX $FLAGS -Iinclude -Isrc -c "$program" -o "$OBJ_DIR/program_$(basename "$program" .cpp).o"
done
Jwait
rm -f "$OUT/libengine.a"
emar rcs "$OUT/libengine.a" $OBJS

LINK="-O2 --use-port=emdawnwebgpu -sJSPI -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB -sENVIRONMENT=web"
LINK="$LINK -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORTED_RUNTIME_METHODS=FS,callMain -sINVOKE_RUN=0 -sFORCE_FILESYSTEM=1"
for program in "${programs[@]}"; do
    n=$(basename "$program" .cpp)
    J em++ $LINK "$OBJ_DIR/program_$n.o" "$OBJ_DIR/shaders_embed.o" "$OUT/libengine.a" -o "$OUT/$n.js"
done
Jwait
echo "-- ok: ${#programs[@]} programs in $OUT"

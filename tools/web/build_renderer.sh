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
rm -rf "$OBJ_DIR"      # a stale object would be linked without a word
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

FLAGS="-std=c++17 -O2 -fno-rtti -fno-exceptions -pthread -isystem $OUT/include --use-port=emdawnwebgpu"
# src before src/game, as in the native build: both have a figure/ folder
FLAGS="$FLAGS -Iinclude -Isrc -Isrc/game -Isrc/film -Ithirdparty/meshoptimizer -Ithirdparty/xatlas"
FLAGS="$FLAGS ${DAI_WEB_CFLAGS:-}"       # for a sanitizer run
# hundreds of files that rarely change between two runs
if command -v ccache >/dev/null 2>&1; then export EM_COMPILER_WRAPPER=ccache; fi
CXX=em++
ARCH=""
OBJS=""
. tools/parallel.sh
. tools/sources.sh
# Everything a game or a render test reaches for goes into one archive; a program links only
# what it uses. Sound only where Aulos is (AULOS). Scripts only where quickjs is there (QJS).
TALOS=${TALOS:-$PWD/../talos}
# threads share memory, so every object needs -pthread, TALOS included
CXX=em++ TAL_LIB_ONLY=1 TAL_OUT_SUFFIX=-wasm-mt TAL_EXTRA=-pthread bash "$TALOS/build.sh" release
AULOS=${AULOS:-$PWD/../aulos}
AUDIO_DEF=-DDAI_NO_AUDIO
AUDIO_LINK=""
if [ -f "$AULOS/include/aulos.h" ]; then
    # Aulos plays through miniaudio, which on the web runs in an AudioWorklet. Its mixer needs far
    # more than the 128 KB that thread gets by default.
    AUDIO_DEF="-I$AULOS/include"
    AUDIO_LINK="-sAUDIO_WORKLET=1 -sWASM_WORKERS=1"
    AUDIO_FLAGS="-O2 -pthread -msimd128 -DMA_ENABLE_AUDIO_WORKLETS -DMA_AUDIO_WORKLETS_THREAD_STACK_SIZE=1048576 -I$AULOS/include -I$AULOS/src -I$AULOS/extern"
    J emcc $AUDIO_FLAGS -c "$AULOS/src/core/miniaudio_impl.c" -o "$OBJ_DIR/aulos_miniaudio.o"
    OBJS="$OBJS $OBJ_DIR/aulos_miniaudio.o"
    for f in $(find "$AULOS/src" -name '*.cpp' | sort); do
        o="$OBJ_DIR/aulos_$(echo "${f#"$AULOS/src/"}" | tr / _ | sed 's/\.cpp$/.o/')"
        # speech must come out the same to the last bit on every machine, as in Aulos' own build
        J em++ -std=c++17 $AUDIO_FLAGS -ffp-contract=off -c "$f" -o "$o"
        OBJS="$OBJS $o"
    done
else
    echo "   no Aulos at $AULOS (set AULOS): the game stays silent"
fi
compile audio $AUDIO_DEF
compile sim $AUDIO_DEF
compile talos -I"$TALOS/TalC"
for group in document particles material render window_web webgpu gputex media model_view hdr font ui daitex modelling \
             modelling_vendor human motion light light_bake zip nav json_write net editor; do
    compile $group
done
QJS=${QJS:-$PWD/extern/quickjs}
if [ -f "$QJS/quickjs.c" ]; then
    compile game -DDAI_WITH_SCRIPT $AUDIO_DEF -I"$QJS"
    compile script -DDAI_WITH_SCRIPT $AUDIO_DEF -I"$QJS" -ffp-contract=off
    for c in quickjs libregexp libunicode dtoa; do
        J emcc -O2 -pthread -D_GNU_SOURCE -I"$QJS" -c "$QJS/$c.c" -o "$OBJ_DIR/qjs_$c.o"
        OBJS="$OBJS $OBJ_DIR/qjs_$c.o"
    done
else
    echo "   no quickjs at $QJS (set QJS): games with scripts cannot be linked"
    compile game $AUDIO_DEF
fi
J $CXX $FLAGS -Iinclude -c "$OUT/dai_shaders_embed.cpp" -o "$OBJ_DIR/shaders_embed.o"
for program in "${programs[@]}"; do
    J $CXX $FLAGS -Iinclude -Isrc -c "$program" -o "$OBJ_DIR/program_$(basename "$program" .cpp).o"
done
Jwait
rm -f "$OUT/libengine.a"
emar rcs "$OUT/libengine.a" $OBJS

LINK="-O2 --use-port=emdawnwebgpu -sJSPI -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=8MB -sENVIRONMENT=web,worker"
# a join blocks the main thread, which then cannot start a worker: they have to exist already.
# Twice the cores: texture workers, their row threads and the particle painters are alive at once,
# and one short of that the load never ends.
LINK="$LINK -pthread -sDEFAULT_PTHREAD_STACK_SIZE=2MB -sPTHREAD_POOL_SIZE=navigator.hardwareConcurrency*2+8"
# the default allocator has one lock: threads that allocate per glyph or per block spend a frame waking each other
LINK="$LINK -sMALLOC=mimalloc"
LINK="$LINK -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORTED_RUNTIME_METHODS=FS,ENV,callMain,PThread -sINVOKE_RUN=0 -sFORCE_FILESYSTEM=1 -lidbfs.js"
for program in "${programs[@]}"; do
    n=$(basename "$program" .cpp)
    J em++ $LINK $AUDIO_LINK ${DAI_WEB_LINK_FLAGS:-} "$OBJ_DIR/program_$n.o" "$OBJ_DIR/shaders_embed.o" "$OUT/libengine.a" \
        "$TALOS/build-wasm-mt/libtalos.a" -o "$OUT/$n.js"
done
Jwait
echo "-- ok: ${#programs[@]} programs in $OUT"

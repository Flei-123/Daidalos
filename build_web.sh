#!/usr/bin/env bash
# WebAssembly build of the simulation core, Talos physics included.
#
# The renderer is not part of this: Vulkan has no web equivalent, so a browser
# build needs a WebGPU backend behind dai_render.h - which is exactly the swap
# the RHI boundary was built for. What DOES port unchanged is the part that is
# hard to port: the deterministic tick, snapshots, rollback, the input ring and
# the scene layer.
#
#   EMSDK=/path/to/emsdk ./build_web.sh      (or have em++ on PATH)
#
# Needs ./build.sh to have run: the last step compares the wasm checksums with
# the native ones.
set -euo pipefail
cd "$(dirname "$0")"

if ! command -v em++ >/dev/null 2>&1; then
    [ -f "${EMSDK:-}/emsdk_env.sh" ] || {
        echo "em++ not found: put it on PATH or set EMSDK to your emsdk directory" >&2
        exit 1
    }
    # shellcheck disable=SC1091
    source "$EMSDK/emsdk_env.sh" >/dev/null 2>&1
fi

TALOS=${TALOS:-$PWD/../talos}
[ -f "$TALOS/TalC/talos.h" ] || { echo "Talos not found at $TALOS (set TALOS)" >&2; exit 1; }
CXX=em++ TAL_LIB_ONLY=1 TAL_OUT_SUFFIX=-wasm bash "$TALOS/build.sh" release
TALOS_WASM="$TALOS/build-wasm/libtalos.a"

mkdir -p build/web
# -ffp-contract=off: wasm has no fused multiply-add, so the native core must not
# contract either if both are to reach the same numbers.
FLAGS="-std=c++17 -O2 -fno-rtti -fno-exceptions -ffp-contract=off -DDAI_NO_AUDIO -Iinclude -Isrc"

OBJS=""
for src in dai_engine dai_constraints dai_surface physics_null physics_talos physics_talos_vehicle dai_audio dai_scene dai_scene_instances dai_particles dai_input; do
    em++ $FLAGS -I"$TALOS/TalC" -c "src/$src.cpp" -o "build/web/$src.o"
    OBJS="$OBJS build/web/$src.o"
done

# 1. the headless self check: same scenes as the native build
em++ $FLAGS tools/web_headless.cpp $OBJS "$TALOS_WASM" \
     -s ENVIRONMENT=node,web -s ALLOW_MEMORY_GROWTH=1 \
     -o build/web/daidalos_web.js
echo "-- ok: build/web/daidalos_web.js ($(stat -c%s build/web/daidalos_web.wasm) bytes of wasm)"

# 2. the actual library for a web client: a flat C API, no main()
EXPORTS='["_dai_web_create","_dai_web_destroy","_dai_web_body","_dai_web_impulse","_dai_web_step","_dai_web_tick","_dai_web_checksum","_dai_web_transforms","_dai_web_transform_ptr","_dai_web_input","_dai_web_rollback","_dai_web_body_count","_dai_web_version","_malloc","_free"]'
em++ $FLAGS tools/web_api.cpp $OBJS "$TALOS_WASM" \
     -s ENVIRONMENT=node,web -s ALLOW_MEMORY_GROWTH=1 -s MODULARIZE=1 -s EXPORT_NAME=Daidalos \
     -s EXPORTED_FUNCTIONS="$EXPORTS" \
     -s EXPORTED_RUNTIME_METHODS='["ccall","cwrap","HEAPF32","UTF8ToString"]' \
     -o build/web/daidalos.js
echo "-- ok: build/web/daidalos.js ($(stat -c%s build/web/daidalos.wasm) bytes of wasm)"

# 3. TypeScript declarations, generated from the same list
python3 tools/gen_dts.py build/web/daidalos.d.ts
echo "-- ok: build/web/daidalos.d.ts"

# 4. the gate: native and wasm must agree
bash tools/check_web_determinism.sh

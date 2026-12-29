#!/usr/bin/env bash
# Compiles shaders/*.vert and *.frag to SPIR-V beside them. Callers: build.sh,
# and the Windows release build, which embeds the result (build_win.sh).
#
# What sends rays (walk_scene) is compiled twice: NAME.units.spv asks the ray units of
# the graphics card (shaders/include/ray_query.glsl), which not every card can load.
set -euo pipefail
cd "$(dirname "$0")/.."

echo "-- shaders"
if ! command -v glslangValidator >/dev/null 2>&1; then
    echo "   glslangValidator missing - using the .spv files already in shaders/"
    exit 0
fi
mkdir -p build

# A failed shader compile used to leave the previous .spv in place, so the
# renderer silently kept running the OLD shader - which cost an afternoon
# of "why do the lights do nothing". Fail loudly instead.
compile() {     # SHADER OUTPUT [OPTION...]
    local shader=$1 out=$2 log; log=build/glsl_$(basename "$2").log
    shift 2
    if ! glslangValidator -V "$@" "$shader" -o "$out.new" >"$log" 2>&1; then
        echo "   !! shader $out failed to compile:"; sed -n '1,12p' "$log"; exit 1
    fi
    mv "$out.new" "$out"
}

# Every shader in the folder: a hand kept list once left lines.* out, which
# only a fresh checkout noticed (the renderer then finds no SPIR-V).
for s in shaders/*.vert shaders/*.frag; do
    compile "$s" "$s.spv"
    if grep -q walk_scene "$s.spv"; then
        compile "$s" "$s.units.spv" --target-env vulkan1.2 -DRAY_UNITS
    fi
done

#!/usr/bin/env bash
# Compiles shaders/*.vert and *.frag to SPIR-V beside them. Callers: build.sh,
# and the Windows release build, which embeds the result (build_win.sh).
set -euo pipefail
cd "$(dirname "$0")/.."

echo "-- shaders"
mkdir -p build
if command -v glslangValidator >/dev/null 2>&1; then
    # A failed shader compile used to leave the previous .spv in place, so the
    # renderer silently kept running the OLD shader - which cost an afternoon
    # of "why do the lights do nothing". Fail loudly instead.
    # post.* are the post processing chain (src/rhi_vulkan_post.cpp). They go
    # through the same loop as everything else so that a broken post shader
    # stops the build here rather than at the first frame that switches the
    # chain on - which could be weeks later.
    # Every shader in the folder: a hand kept list once left lines.* out, which
    # only a fresh checkout noticed (the renderer then finds no SPIR-V).
    for s in shaders/*.vert shaders/*.frag; do
        s=${s#shaders/}
        if ! glslangValidator -V "shaders/$s" -o "shaders/$s.spv.new" >build/glsl_$s.log 2>&1; then
            echo "   !! shader $s failed to compile:"; sed -n '1,12p' build/glsl_$s.log; exit 1
        fi
        mv "shaders/$s.spv.new" "shaders/$s.spv"
    done
else
    echo "   glslangValidator missing - using the .spv files already in shaders/"
fi

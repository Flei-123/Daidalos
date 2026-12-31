#!/usr/bin/env bash
# Fetches the programs tools/web/shaders/to_wgsl.py runs, into $DAI_SHADER_TOOLS.
# SPIRV-Tools is built from source: distribution packages are too old for
# --split-combined-image-sampler.
set -euo pipefail
HOME_DIR=${DAI_SHADER_TOOLS:-$HOME/.cache/dai-shader-tools}
NAGA_VERSION=31.0.0
SPIRV_TOOLS_TAG=${SPIRV_TOOLS_TAG:-main}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$HOME_DIR/bin"

cargo install --quiet --locked naga-cli --version "$NAGA_VERSION" --root "$HOME_DIR"

git clone --quiet --depth 1 --branch "$SPIRV_TOOLS_TAG" https://github.com/KhronosGroup/SPIRV-Tools "$work/SPIRV-Tools"
git clone --quiet --depth 1 https://github.com/KhronosGroup/SPIRV-Headers "$work/SPIRV-Tools/external/spirv-headers"
cmake -S "$work/SPIRV-Tools" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DSPIRV_SKIP_TESTS=ON
cmake --build "$work/build" -j "$(nproc)" --target spirv-as spirv-dis spirv-opt spirv-val
for tool in spirv-as spirv-dis spirv-opt spirv-val; do cp "$work/build/tools/$tool" "$HOME_DIR/bin/"; done

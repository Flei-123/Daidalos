#!/usr/bin/env bash
# The Windows programs of a release, from a clean tree: shaders, engine, editor,
# game runtime, dai and dai_pack. Callers: CI (job "windows") and a developer
# who wants to try a package before tagging it.
set -euo pipefail
cd "$(dirname "$0")/../.."

TALOS=${TALOS:-$PWD/../talos}
AULOS=${AULOS:-$PWD/../aulos}
# build_win.sh goes on without them (no physics, no sound). A release must not.
for lib in "$TALOS/build-win/libtalos.a" "$AULOS/build-win/libaulos.a"; do
    [ -f "$lib" ] || { echo "release build: $lib is missing"; exit 1; }
done

tools/build_shaders.sh
./build_win.sh
tools/build_runtime.sh windows
x86_64-w64-mingw32-strip build-win/editor_demo.exe build-win/dai.exe \
    build-win/dai_pack.exe build-win/daidalos_runtime.exe

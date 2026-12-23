#!/usr/bin/env bash
# Gate: the simulation reaches the same checksum natively and in WebAssembly,
# with both physics backends, and the web API behaves under node.
#
#   tools/check_web_determinism.sh      needs ./build.sh and ./build_web.sh
set -euo pipefail
cd "$(dirname "$0")/.."

TALOS=${TALOS:-$PWD/../talos}
AULOS=${AULOS:-$PWD/../aulos}
[ -f build/libdaidalos.a ] || { echo "build/libdaidalos.a is missing - run ./build.sh" >&2; exit 1; }
[ -f build/web/daidalos_web.js ] || { echo "wasm build is missing - run ./build_web.sh" >&2; exit 1; }

libs="$TALOS/build/libtalos.a"
[ -f "$AULOS/build/libaulos.a" ] && libs="$AULOS/build/libaulos.a $libs"

out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
# shellcheck disable=SC2086
g++ -std=c++17 -O2 -pthread -ffp-contract=off -Iinclude tools/web_headless.cpp \
    build/libdaidalos.a $libs -lm -ldl -o "$out/native"

"$out/native" > "$out/native.log"
node build/web/daidalos_web.js > "$out/wasm.log"
grep -E '^(backend|CHECKSUM|rollback)' "$out/native.log" > "$out/native.sum"
grep -E '^(backend|CHECKSUM|rollback)' "$out/wasm.log" > "$out/wasm.sum"
cat "$out/wasm.sum"
if ! diff "$out/native.sum" "$out/wasm.sum"; then
    echo "-- web determinism gate: FAILED (< native, > wasm)"
    exit 1
fi
if grep -q DIVERGED "$out/wasm.sum"; then
    echo "-- web determinism gate: FAILED (rollback diverged)"
    exit 1
fi
node tests/test_web.mjs
echo "-- web determinism gate: ok"

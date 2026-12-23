#!/usr/bin/env bash
# Builds and runs the behaviour comparison. Needs extern/quickjs (built by
# ./build.sh) and a Firn toolchain: FIRNC, default the newest in ~/.firn.
set -euo pipefail
cd "$(dirname "$0")"
ROOT=$(cd ../.. && pwd)

FIRN_HOME=$(ls -d "$HOME"/.firn/versions/*/ | sort -V | tail -1)
FIRNC=${FIRNC:-${FIRN_HOME}bin/firnc}
[ -x "$FIRNC" ] || { echo "no firnc at $FIRNC (set FIRNC)" >&2; exit 1; }
[ -f "$ROOT/extern/quickjs/libquickjs.a" ] || { echo "extern/quickjs is not built" >&2; exit 1; }

out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
CXXFLAGS="-std=c++17 -O2 -Wall -Wno-unused-parameter -I$ROOT/include -I$ROOT/extern/quickjs"

g++ $CXXFLAGS -shared -fPIC behaviour.cpp -o "$out/cpp.so"
g++ $CXXFLAGS -shared -fPIC -DUSE_POSITION behaviour.cpp -o "$out/cpp_position.so"
FIRNLIB=${FIRNLIB:-${FIRN_HOME}lib} "$FIRNC" --shared --opt-level=release-fast -o "$out/firn.so" behaviour.fi
g++ $CXXFLAGS host.cpp world.cpp script.cpp "$ROOT/extern/quickjs/libquickjs.a" \
    -ldl -lm -lpthread -o "$out/host"

"$out/host" "$out/cpp.so" "$out/cpp_position.so" "$out/firn.so" behaviour.js

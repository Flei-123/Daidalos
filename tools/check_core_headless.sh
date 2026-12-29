#!/usr/bin/env bash
# Gate: the engine core, the game session and the agent tool carry no editor
# code. Turns red on an editor include in their sources, on an editor symbol in
# their archives, or when the archives stop linking without the editor library.
#
#   tools/check_core_headless.sh      needs ./build.sh to have run
set -euo pipefail
cd "$(dirname "$0")/.."

fail=0
report() { echo "   !! $1"; fail=1; }

if grep -rnE '#include "dai_(editor|editor_ui|dock|show|show_ui)\.h"' \
       src/game src/agent src/hud include/dai_hud.h examples/runtime_main.cpp 2>/dev/null; then
    report "editor header included by the headless side (lines above)"
fi

CORE="build/libdaidalos.a build/libdaidalos_vk.a build/libdaidalos_game.a"
for archive in $CORE build/libdaidalos_model.a; do
    [ -f "$archive" ] || { report "$archive is missing - run ./build.sh"; continue; }
    found=$(nm -C "$archive" | grep -E '\bdai_(editor|dock|show)(_[a-z0-9_]+)?\b' | head -5 || true)
    [ -z "$found" ] || { report "editor symbols in $archive:"; echo "$found" | sed 's/^/      /'; }
done

if [ "$fail" = 0 ]; then
    # Every object of the three archives at once: a reference into the editor
    # from any of them is an undefined symbol here. The game takes motions and
    # speech from the model library.
    TALOS=${TALOS:-$PWD/../talos}
    AULOS=${AULOS:-$PWD/../aulos}
    libs=""
    [ -f "$AULOS/build/libaulos.a" ] && libs="$AULOS/build/libaulos.a"
    [ -f "$TALOS/build/libtalos.a" ] && libs="$libs $TALOS/build/libtalos.a"
    [ -f extern/quickjs/libquickjs.a ] && libs="extern/quickjs/libquickjs.a $libs"
    [ -f /usr/include/X11/Xlib.h ] && libs="$libs -lX11"
    out=$(mktemp -d)
    trap 'rm -rf "$out"' EXIT
    echo 'int main() { return 0; }' > "$out/main.cpp"
    # shellcheck disable=SC2086
    g++ -pthread "$out/main.cpp" -Wl,--whole-archive build/libdaidalos_game.a \
        build/libdaidalos_vk.a build/libdaidalos.a -Wl,--no-whole-archive \
        build/libdaidalos_model.a $libs -lvulkan -lm -ldl -o "$out/link" 2> "$out/link.log" || {
        report "the headless archives do not link without the editor:"
        grep -m5 'undefined reference' "$out/link.log" | sed 's/^/      /'
    }
fi

[ "$fail" = 0 ] || { echo "-- core headless gate: FAILED"; exit 1; }
echo "-- core headless gate: ok"

#!/usr/bin/env bash
# The web player that "dai export target=web" puts around a game -> build/web/player/
#
#   tools/web/build_player.sh       (needs what build_renderer.sh needs)
#
# A browser offers no system fonts, so the player brings one: DAI_FONT, else DejaVu Sans.
set -euo pipefail
cd "$(dirname "$0")/../.."

tools/web/build_renderer.sh examples/runtime_main.cpp
OUT=build/web/player
rm -rf "$OUT"
mkdir -p "$OUT"
cp build/web/render/runtime_main.* "$OUT/"
cp -r tools/web/player/*.html tools/web/player/*.js tools/web/player/i18n "$OUT/"
cp "${DAI_FONT:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}" "$OUT/font.ttf"
echo "-- ok: $OUT"

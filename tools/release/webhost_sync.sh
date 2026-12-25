#!/usr/bin/env bash
# Runs on the download host (cron, every 5 minutes; installed once, see
# docs/RELEASING.md). Serves the editor of the latest GitHub release together
# with the manifest the installed editors poll.
#
#   webhost_sync.sh                      fetch the latest release if it differs
#   webhost_sync.sh rollback <version>   serve a kept version again and hold
#   webhost_sync.sh resume               follow the releases again
set -euo pipefail

BASE=${DAI_RELEASE_URL:-https://github.com/Flei-123/Daidalos/releases/latest/download}
WEB=${DAI_WEB_ROOT:-/var/www/daidalos}
EXE=$WEB/download/DaidalosEditor.exe
MANIFEST=$WEB/api/version.json
HOLD=$WEB/api/hold

field() { sed -n "s/.*\"$2\": *\"\([^\"]*\)\".*/\1/p" "$1"; }
kept_exe() { echo "$WEB/download/DaidalosEditor-$1.exe"; }
kept_manifest() { echo "$WEB/api/version-$1.json"; }

# A version served once stays on disk: it is the way back.
keep_current() {
    [ -f "$EXE" ] && [ -f "$MANIFEST" ] || return 0
    local version
    version=$(field "$MANIFEST" version)
    cp -p "$EXE" "$(kept_exe "$version")"
    cp -p "$MANIFEST" "$(kept_manifest "$version")"
}

# Rename within one filesystem, so a download never sees half a file. The exe
# goes first: an editor that reads the old manifest in between refuses the new
# bytes by their hash and simply asks again at its next start.
serve() {
    install -m 644 "$1" "$EXE.new"
    install -m 644 "$2" "$MANIFEST.new"
    mv "$EXE.new" "$EXE"
    mv "$MANIFEST.new" "$MANIFEST"
}

sync_latest() {
    [ -e "$HOLD" ] && return 0
    local sha
    # Not local: the EXIT trap runs after the function has returned.
    tmp=$(mktemp -d)
    trap 'rm -rf "$tmp"' EXIT
    # No published release or no network: keep serving what is there.
    curl -fsSL --max-time 30 "$BASE/version.json" -o "$tmp/version.json" || return 0
    sha=$(field "$tmp/version.json" sha256)
    [ -n "$sha" ] || { echo "release manifest has no sha256" >&2; return 1; }
    [ -f "$MANIFEST" ] && [ "$sha" = "$(field "$MANIFEST" sha256)" ] && return 0
    curl -fsSL --max-time 120 "$BASE/DaidalosEditor.exe" -o "$tmp/editor.exe" || return 0
    echo "$sha  $tmp/editor.exe" | sha256sum -c --quiet - ||
        { echo "release editor does not match its manifest" >&2; return 1; }
    keep_current
    serve "$tmp/editor.exe" "$tmp/version.json"
    echo "$(date -u +%FT%TZ) serving $(field "$MANIFEST" version) $sha"
}

# Installed editors compare hashes, not numbers: they follow a rollback too.
rollback() {
    local version=${1:?usage: webhost_sync.sh rollback <version>}
    [ -f "$(kept_exe "$version")" ] && [ -f "$(kept_manifest "$version")" ] ||
        { echo "no kept version $version in $WEB" >&2; return 1; }
    touch "$HOLD"
    keep_current
    serve "$(kept_exe "$version")" "$(kept_manifest "$version")"
    echo "$(date -u +%FT%TZ) rolled back to $version, holding"
}

case "${1:-sync}" in
sync)     sync_latest ;;
rollback) rollback "${2:-}" ;;
resume)   rm -f "$HOLD"; sync_latest ;;
*)        echo "usage: webhost_sync.sh [sync|rollback <version>|resume]" >&2; exit 2 ;;
esac

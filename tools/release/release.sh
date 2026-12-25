#!/usr/bin/env bash
# The two steps of a release. Both only push a git tag; CI does the work, so
# neither a GitHub token nor a login on the download host is needed.
#
#   tools/release/release.sh candidate   test, build, package: a GitHub PRE-release
#   tools/release/release.sh publish     make that pre-release the latest one;
#                                        the download host picks it up (docs/RELEASING.md)
set -euo pipefail
cd "$(dirname "$0")/../.."

fail() { echo "release: $*" >&2; exit 1; }

version=$(python3 tools/release/package.py --print-version)
git fetch --quiet --tags origin

case "${1:-}" in
candidate)
    python3 tools/release/package.py --check
    [ -z "$(git status --porcelain --untracked-files=no)" ] || fail "uncommitted changes"
    [ "$(git rev-parse HEAD)" = "$(git rev-parse origin/main)" ] || fail "HEAD is not origin/main"
    git rev-parse -q --verify "refs/tags/v$version" >/dev/null &&
        fail "v$version exists: raise include/dai_version.h"
    git tag -a "v$version" -m "Daidalos $version"
    git push origin "refs/tags/v$version"
    ;;
publish)
    git rev-parse -q --verify "refs/tags/v$version" >/dev/null || fail "no candidate v$version"
    git tag -a "publish-v$version" -m "Publish Daidalos $version" "v$version^{commit}"
    git push origin "refs/tags/publish-v$version"
    ;;
*)
    fail "usage: release.sh candidate|publish"
    ;;
esac

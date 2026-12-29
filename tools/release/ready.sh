#!/usr/bin/env bash
# Puts the engine as it was just built and tested where films and other chats use it without building:
#
#   tools/release/ready.sh [FOLDER]          default /root/projects/dai-ready
#
# FOLDER is a link to a copy named after the commit: whoever is working with the one before keeps it.
set -euo pipefail
cd "$(dirname "$0")/../.."

FOLDER=${1:-/root/projects/dai-ready}
KEPT=2
COPIES="$(dirname "$FOLDER")/.$(basename "$FOLDER")"
COMMIT=$(git rev-parse --short=12 HEAD)

[ -z "$(git status --porcelain --untracked-files=no -- src include shaders tools)" ] || { echo "!! uncommitted changes: this is not what was tested"; exit 1; }
for program in build/dai build-win/dai.exe; do
    [ -x "$program" ] || { echo "!! no $program, build it first"; exit 1; }
done

rm -rf "$COPIES/$COMMIT.part"
mkdir -p "$COPIES/$COMMIT.part"/{build,build-win}
git archive HEAD | tar -x -C "$COPIES/$COMMIT.part"
cp build/dai "$COPIES/$COMMIT.part/build/"
cp build-win/dai.exe "$COPIES/$COMMIT.part/build-win/"
rm -rf "${COPIES:?}/$COMMIT"
mv "$COPIES/$COMMIT.part" "$COPIES/$COMMIT"
ln -sfn "$COPIES/$COMMIT" "$FOLDER"
ls -1dt "$COPIES"/* | tail -n +$((KEPT + 1)) | xargs -r rm -rf
echo "$FOLDER is $COMMIT, $("$FOLDER/build/dai" --version)"

# The blockout round's pictures: the room built through dai_doc in C++, drawn
# by the real editor with the blockout host attached - the CSG wall with its
# door hole, the stairs, the arch, the socket gizmo, and the modifier stack's
# three (16..18: the same block without and with a bevel, a stair built by an
# array of one step, a mirrored bracket - inspector open on the stack). Two sizes, same as the
# drone show sets: `wide-` at 1920x1080 and `narrow-` at 1100x700, where a
# panel that guesses its layout collides with itself. Compiled by the same
# script that runs it, for the reason build_modeling_shot.sh gives.
blockout_set() {
    local tag=$1 w=$2 h=$3
    if [ -z "$tag" ]; then
        on_screen timeout 600 ./tools/build_blockout_shot.sh "$SHOTS" "$w" "$h"
    elif [ -x build/blockout_shot ]; then
        on_screen timeout 600 ./build/blockout_shot "$SHOTS" "$w" "$h" --prefix "$tag"
    else
        echo "blockout_shot was not compiled"; false
    fi
}

if [ -f tools/blockout_shot.cpp ]; then
    # Three sizes, and only the first of them compiles the tool - the same
    # shape the modeling shots use, for the same reason. The plain 1600x900
    # names are in the set because they are in git: leaving them out meant the
    # repository kept a `16-modifier-bevel.png` from an older layout next to the
    # current `wide-` and `narrow-` ones, which is a stale picture that looks
    # exactly as current as the two beside it.
    for SET in 1600x900: 1920x1080:wide- 1100x700:narrow-; do
        DIM=${SET%%:*}; TAG=${SET#*:}
        SW=${DIM%%x*}; SH=${DIM##*x}
        picture "blockout_shot ${TAG:-plain}" "blockout_shot(${SW}x${SH})" \
                "$SHOTS/${TAG}14..15-blockout-*, ${TAG}16..19-modifier-*.png ${SW}x${SH}" blockout_set "$TAG" "$SW" "$SH"
    done
else
    absent blockout_shot
fi

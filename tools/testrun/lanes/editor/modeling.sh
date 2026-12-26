# The modelling round's pictures: a room built through the bridge, in the real
# editor, with the blockout, the materials and the door socket in it.
# tools/build_modeling_shot.sh compiles the tool as well as running it - see
# the note at the top of that file for why a compile happens here at all.
#
# Three sets, like the drone show's: the plain names at 1600x900, `wide-` at
# 1920x1080 and `narrow-` at 1100x700. Only the first one compiles the tool;
# the other two run the binary it just made, because compiling the same
# translation unit three times to take three pictures is two minutes of nothing.
#
# And a check that is not a picture: shot 13 is taken by the BRIDGE, from the
# camera the bridge was handed, while 12 is taken from C++ - so if the two files
# are byte identical the bridge's camera was ignored and the "photograph from
# here" command is decoration. md5sum of both, and equal turns the run red.
modeling_set() {
    local tag=$1 w=$2 h=$3 rc
    if [ -z "$tag" ]; then
        on_screen timeout 600 ./tools/build_modeling_shot.sh "$SHOTS" "$w" "$h"
    elif [ -x build/modeling_shot ]; then
        on_screen timeout 600 ./build/modeling_shot "$SHOTS" "$w" "$h" --prefix "$tag"
    else
        echo "modeling_shot was not compiled"; false
    fi || return $?
    local m12 m13
    m12=$(md5sum "$SHOTS/${tag}12-modeling-materials.png" 2>/dev/null | cut -d' ' -f1)
    m13=$(md5sum "$SHOTS/${tag}13-modeling-bridge-shot.png" 2>/dev/null | cut -d' ' -f1)
    if [ -n "$m13" ] && [ "$m12" = "$m13" ]; then
        echo "    ${tag}12 and ${tag}13 are the same file ($m12) - the bridge's camera was ignored"
        return 90
    fi
}

if [ -f tools/modeling_shot.cpp ]; then
    for SET in 1600x900: 1920x1080:wide- 1100x700:narrow-; do
        DIM=${SET%%:*}; TAG=${SET#*:}
        SW=${DIM%%x*}; SH=${DIM##*x}
        picture "modeling_shot ${TAG:-plain}" "modeling_shot(${SW}x${SH})" "$SHOTS/${TAG}10..13-modeling-*.png ${SW}x${SH}" \
                modeling_set "$TAG" "$SW" "$SH"
    done
else
    absent modeling_shot
fi

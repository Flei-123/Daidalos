# Sourced by the build scripts, after tools/parallel.sh: the groups of
# tools/sources.txt as file names and as compiled objects.

# Files of the given groups, one per line. An unknown group is an error.
sources() {
    python3 tools/check_sources.py --files "$@"
}

# Unique per file, unlike the bare name: src/hud/draw.cpp -> hud_draw.o
object_name() {
    local name=${1#src/}
    name=${name%.cpp}.o
    echo "${name//\//_}"
}

# compile <group> [flags...]: queues every file of the group with $CXX $FLAGS
# $ARCH; the objects go to $OBJ_DIR and their names are added to $OBJS.
compile() {
    local group=$1 files file object
    shift
    files=$(sources "$group")       # on its own line: errexit sees it fail
    for file in $files; do
        object="$OBJ_DIR/$(object_name "$file")"
        local std=
        # Clay's header needs C++20; the later -std wins over the one in $FLAGS
        [ "$file" = src/uikit/layout_clay.cpp ] && std=-std=c++20
        # shellcheck disable=SC2086
        J $CXX $FLAGS $ARCH $std -Iinclude -Isrc "$@" -c "$file" -o "$object"
        OBJS="$OBJS $object"
    done
}

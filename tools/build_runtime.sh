#!/usr/bin/env bash
# Builds the RUNTIME TEMPLATE - the shipped game binary - and the packer.
#
#   tools/build_runtime.sh            both targets, whichever is possible
#   tools/build_runtime.sh linux      build/daidalos_runtime, build/dai_pack
#   tools/build_runtime.sh windows    build-win/daidalos_runtime.exe, dai_pack.exe
#
# This is deliberately NOT part of build.sh or build_win.sh: those two are
# someone else's file right now. It links against the archives they produce, so
# the runtime is built from exactly the objects the editor is built from - same
# flags, same Jolt defines, same renderer. Run ./build.sh (or ./build_win.sh)
# first; this script says so if you have not.
#
# What the runtime template is FOR: dai_project_export copies it and appends
# the project archive to the copy. Nothing is compiled at export time. That is
# the Godot model, and the reason a user needs no toolchain to ship a game.
#
#   ./build.sh
#   tools/build_runtime.sh linux
#   build/dai_pack export projects/MyGame build/daidalos_runtime /tmp/MyGame
#   /tmp/MyGame                      <- one file, runs anywhere
set -euo pipefail
cd "$(dirname "$0")/.."

WHICH=${1:-both}
TALOS=${TALOS:-$PWD/../talos}
AULOS=${AULOS:-$PWD/../aulos}

# The engine's own flags; keep them in step with build.sh.
FLAGS="-std=c++17 -O3 -fno-rtti -fno-exceptions -ffp-contract=fast -pthread -Wall -Wno-unused-parameter"
ARCH="-mavx2 -mbmi -mpopcnt -mlzcnt -mf16c -mfma -mfpmath=sse"

built_any=0
SKIPPED=3          # a target whose prerequisites are missing

# ---------------------------------------------------------------- linux
build_linux() {
    if [ ! -f build/libdaidalos.a ] || [ ! -f build/libdaidalos_vk.a ]; then
        echo "-- linux: skipped (no build/libdaidalos*.a - run ./build.sh first)"
        return "$SKIPPED"
    fi
    echo "-- linux runtime"
    mkdir -p build

    AUDIO_LIB=""
    [ -f "$AULOS/build/libaulos.a" ] && AUDIO_LIB="$AULOS/build/libaulos.a"
    TALOS_LIB=""
    [ -f "$TALOS/build/libtalos.a" ] && TALOS_LIB="$TALOS/build/libtalos.a"
    X11_LIB=""
    [ -f /usr/include/X11/Xlib.h ] && X11_LIB="-lX11"

    # The archive layer and the exporter, compiled here rather than taken from
    # build.sh - they are new files and build.sh does not know about them yet.

    # The game session (src/game/) plus the archive layer and the script
    # runtime: what the shipped game and the agent tool share. No editor code.
    SCRIPT_LIB=""
    SCRIPT_DEF=""
    SCRIPT_INC=""
    if [ -f extern/quickjs/libquickjs.a ]; then
        SCRIPT_LIB="extern/quickjs/libquickjs.a"
        SCRIPT_DEF="-DDAI_WITH_SCRIPT"
        SCRIPT_INC="-Iextern/quickjs"
    else
        echo "-- linux runtime: skipped (extern/quickjs/libquickjs.a missing - a game needs scripts)"
        return "$SKIPPED"
    fi

    # music.* and sound.* talk to the Aulos studio
    AUDIO_DEF="-DDAI_NO_AUDIO"
    [ -n "$AUDIO_LIB" ] && AUDIO_DEF="-I$AULOS/include"

    INCLUDES="-Iinclude -Isrc -Isrc/game -Isrc/film $SCRIPT_INC"
    mkdir -p build/game build/agent
    rm -f build/libdaidalos_game.a build/game/*.o build/agent/*.o
    # Globs: a new command module (src/agent/commands/*.cpp) needs no line here.
    . tools/parallel.sh
    for f in src/game/*.cpp src/film/*.cpp src/film/title/*.cpp src/land/*.cpp src/light/*.cpp src/dai_hdr.cpp src/dai_vfs.cpp src/dai_export.cpp src/dai_script.cpp src/dai_json_write.cpp; do
        J g++ $FLAGS $ARCH $SCRIPT_DEF $INCLUDES -c "$f" -o "build/game/$(basename "$f" .cpp).o"
    done
    for f in src/agent/*.cpp src/agent/commands/*.cpp; do
        J g++ $FLAGS $ARCH $SCRIPT_DEF $AUDIO_DEF $INCLUDES -Isrc/agent -c "$f" -o "build/agent/$(basename "$f" .cpp).o"
    done
    Jwait
    ar rcs build/libdaidalos_game.a build/game/*.o

    VKLIBS="build/libdaidalos_vk.a build/libdaidalos.a build/libdaidalos_vk.a \
            $AUDIO_LIB $TALOS_LIB -lvulkan $X11_LIB -lpthread -lm"

    g++ $FLAGS $ARCH $SCRIPT_DEF $INCLUDES examples/runtime_main.cpp \
        build/libdaidalos_game.a $SCRIPT_LIB $VKLIBS -o build/daidalos_runtime
    echo "   ok: build/daidalos_runtime"

    # The agent tool. Objects, not an archive: command modules register
    # themselves from a static initialiser, which an archive would drop.
    g++ -pthread build/agent/*.o build/libdaidalos_game.a $SCRIPT_LIB build/libdaidalos_model.a $VKLIBS -ldl -o build/dai
    echo "   ok: build/dai"

    # The packer. No renderer, no physics: it reads directories and writes an
    # archive, so it links four files and nothing else.
    g++ -std=c++17 -O2 -Wall -Wno-unused-parameter -Iinclude -Isrc \
        tools/dai_pack.cpp src/dai_vfs.cpp src/dai_export.cpp src/dai_project.cpp \
        -o build/dai_pack
    echo "   ok: build/dai_pack"

    # The archive format's own test. Run here rather than merely built: the
    # byte layout, the append and the path rules are things that break silently
    # and only show up on the machine the game was handed to.
    g++ -std=c++17 -O2 -Wall -Wno-unused-parameter -Iinclude -Isrc \
        tests/test_vfs.cpp src/dai_vfs.cpp src/dai_export.cpp src/dai_project.cpp \
        -o build/test_vfs
    ./build/test_vfs

    # A self check that costs a second and catches the one mistake that would
    # otherwise only show up on someone else's machine: a runtime template that
    # cannot find an archive appended to it.
    if [ -d projects/Untitled ]; then
        ./build/dai_pack export projects/Untitled build/daidalos_runtime \
            build/_runtime_selftest >/dev/null
        ./build/dai_pack verify build/_runtime_selftest | sed 's/^/   selftest: /'
        rm -f build/_runtime_selftest build/_runtime_selftest.log
    fi
    return 0
}

# -------------------------------------------------------------- windows
build_windows() {
    CXX=${CXX:-x86_64-w64-mingw32-g++-posix}
    if ! command -v "$CXX" >/dev/null 2>&1; then
        echo "-- windows: skipped (no $CXX)"
        return "$SKIPPED"
    fi
    if [ ! -f build-win/libdaidalos.a ] || [ ! -f build-win/libdaidalos_vk.a ]; then
        echo "-- windows: skipped (no build-win/libdaidalos*.a - run ./build_win.sh first)"
        return "$SKIPPED"
    fi
    echo "-- windows runtime"
    OUT=build-win

    # Same flags build_win.sh uses, including -DDAI_NO_AUDIO: Aulos is a
    # separate project and is not part of what the export proves.
    # Audio: in when Aulos has a Windows archive (build_win.sh links the same
    # way). A shipped game with no sound is not a shipped game.
    WAUDIO_LIB=""
    WAUDIO_DEF="-DDAI_NO_AUDIO"
    if [ -f "$AULOS/build-win/libaulos.a" ]; then
        WAUDIO_LIB="$AULOS/build-win/libaulos.a"
        WAUDIO_DEF="-I$AULOS/include"
    fi
    WFLAGS="-std=c++17 -O2 -fno-rtti -fno-exceptions -Wall -Wno-unused-function \
            -DUNICODE -D_UNICODE $WAUDIO_DEF"
    VKINC="$OUT/vkinc"     # per tree: a build next door copying over them breaks this one
    mkdir -p "$VKINC" && cp -r /usr/include/vulkan "$VKINC/" 2>/dev/null || true
    mkdir -p "$VKINC/vk_video" && cp -r /usr/include/vk_video/* "$VKINC/vk_video/" 2>/dev/null || true

    if [ ! -f "$OUT/libvulkan-1.a" ]; then
        x86_64-w64-mingw32-dlltool -d thirdparty/win/vulkan-1.def -l "$OUT/libvulkan-1.a" -D vulkan-1.dll
    fi

    SCRIPT_OBJ=""
    SCRIPT_DEF=""
    SCRIPT_INC=""
    QJS_WIN=${QJS_WIN:-extern/quickjs/libquickjs-win.a}
    if [ -f "$QJS_WIN" ]; then
        # dai_script.o is already inside build_win.sh's libdaidalos.a; only the
        # library itself has to come along.
        SCRIPT_OBJ="$QJS_WIN"
        SCRIPT_DEF="-DDAI_WITH_SCRIPT"
        SCRIPT_INC="-Iextern/quickjs"
    else
        echo "-- windows runtime: skipped (no $QJS_WIN - a game needs scripts)"
        return "$SKIPPED"
    fi

    TALOS_LINK=""
    [ -f "$TALOS/build-win/libtalos.a" ] && TALOS_LINK="$TALOS/build-win/libtalos.a"

    LIBS="$OUT/libdaidalos_vk.a $OUT/libdaidalos.a $OUT/libdaidalos_vk.a \
          ${TALOS_LINK:-} ${WAUDIO_LIB:-} -L$OUT -lvulkan-1 -lwinhttp -lgdi32 \
          -luser32 -lshell32 -lcomdlg32 $SCRIPT_OBJ -lole32 -lwinmm -lavrt -lksuser \
          -static -static-libgcc -static-libstdc++ -lpthread"

    # -mwindows is the whole Windows finish: SUBSYSTEM:WINDOWS, so a double
    # clicked game does not flash a black console box behind its window. The
    # log file next to the exe (see runtime_main.cpp) is what replaces stdout.
    INCLUDES="-Iinclude -Isrc -Isrc/game -Isrc/film $SCRIPT_INC -I$VKINC"
    mkdir -p "$OUT/game"
    rm -f "$OUT/libdaidalos_game.a" "$OUT"/game/*.o
    for f in src/game/*.cpp src/film/*.cpp src/film/title/*.cpp src/land/*.cpp src/dai_vfs.cpp src/dai_export.cpp src/dai_json_write.cpp; do
        $CXX $WFLAGS $SCRIPT_DEF $INCLUDES -c "$f" -o "$OUT/game/$(basename "$f" .cpp).o"
    done
    x86_64-w64-mingw32-ar rcs "$OUT/libdaidalos_game.a" "$OUT"/game/*.o
    $CXX $WFLAGS $SCRIPT_DEF $INCLUDES \
        examples/runtime_main.cpp "$OUT/version.o" "$OUT/libdaidalos_game.a" $LIBS -mwindows \
        -o "$OUT/daidalos_runtime.exe"
    echo "   ok: $OUT/daidalos_runtime.exe"

    # The agent tool, the same as on Linux: pictures, films and measurements
    # on the machines that have a real GPU. Objects, not an archive: command
    # modules register themselves from a static initialiser.
    mkdir -p "$OUT/agent"
    rm -f "$OUT"/agent/*.o
    for f in src/agent/*.cpp src/agent/commands/*.cpp src/assetlib/*.cpp; do
        $CXX $WFLAGS $SCRIPT_DEF $INCLUDES -Isrc/agent -c "$f" -o "$OUT/agent/$(basename "$f" .cpp).o"
    done
    $CXX "$OUT"/agent/*.o "$OUT/version.o" "$OUT/libdaidalos_game.a" $LIBS -lpsapi -o "$OUT/dai.exe"
    echo "   ok: $OUT/dai.exe"

    # The packer runs on Windows too - it is what an editor there calls out to
    # when it does not want to link the exporter in.
    $CXX -std=c++17 -O2 -Wall -Wno-unused-function -Iinclude -Isrc \
        tools/dai_pack.cpp src/dai_vfs.cpp src/dai_export.cpp src/dai_project.cpp "$OUT/version.o" \
        -static -static-libgcc -static-libstdc++ -o "$OUT/dai_pack.exe"
    echo "   ok: $OUT/dai_pack.exe"
    return 0
}

case "$WHICH" in
linux|windows) TARGETS=$WHICH ;;
both)          TARGETS="linux windows" ;;
*) echo "usage: $0 [linux|windows|both]"; exit 2 ;;
esac

# Each target runs as a bare subshell: a function called on the left of && or ||
# loses errexit, and a failed link would then print "ok".
for target in $TARGETS; do
    set +e
    ( set -e; "build_$target" )
    status=$?
    set -e
    case $status in
    0) built_any=1 ;;
    "$SKIPPED") ;;
    *) exit "$status" ;;
    esac
done

[ "$built_any" = "1" ] || { echo "-- nothing built"; exit 1; }
ls -la build/daidalos_runtime build/dai_pack build-win/daidalos_runtime.exe build-win/dai_pack.exe 2>/dev/null | sed 's/^/   /' || true
echo "-- ok"

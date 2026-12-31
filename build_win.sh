#!/bin/bash
# Cross compiles Daidalos for Windows from Linux with mingw-w64.
#
# Why cross compile rather than build on the Windows machine: the build is a
# bash script, the Windows box has no Vulkan SDK and no compiler configured for
# this, and installing 250 MB of SDK to prove a renderer works is the wrong
# trade. mingw-w64 is already here. The Windows machine then only has to *run*
# the result, which is the thing actually being tested.
#
# Two pieces make that possible without any SDK on either side:
#
#   Vulkan: Windows has no libvulkan.so to link against, it has vulkan-1.dll,
#   which the graphics driver puts in System32. An import library generated from
#   a name list (thirdparty/win/vulkan-1.def, see tools/make_vulkan_def.sh) is
#   enough to link against it. A user needs nothing installed.
#
#   because the default win32 thread model has no std::mutex.
#
#   ./build_win.sh   ->   build-win/*.exe   and   build/last_win.log
#
# The log is written by this run itself (same tee re-entry as build.sh):
# tools/run_tests.sh checks that it belongs to the .exe and the sources.
set -e

if [ "${DAI_WIN_LOG:-}" != "1" ]; then
    cd "$(dirname "$0")"
    mkdir -p build
    DAI_WIN_LOG=1 "$0" "$@" 2>&1 | tee build/last_win.log
    exit "${PIPESTATUS[0]}"
fi

CXX=${CXX:-x86_64-w64-mingw32-g++-posix}
MNEMOSYNE=${MNEMOSYNE:-$PWD/../mnemosyne}
TALOS=${TALOS:-$PWD/../talos}
TALOS_WIN_LIB=${TALOS_WIN_LIB:-$TALOS/build-win/libtalos.a}
OUT=build-win

FLAGS="-std=c++17 -O2 -fno-rtti -fno-exceptions -Wall -Wno-unused-function -DUNICODE -D_UNICODE"
# Audio: the windows build used to hardcode -DDAI_NO_AUDIO, so every shipped
# game logged "built without audio" and ran silent while the linker was
# already pulling in ole32/winmm/avrt/ksuser for a backend that was never
# compiled in. Aulos has a mingw library (build-win/libaulos.a); when it
# is there, build WITH sound. Only when it is missing does the stub come back.
AULOS=${AULOS:-$PWD/../aulos}
AUDIO_FLAGS_WIN="-DDAI_NO_AUDIO"
AUDIO_LIB_WIN=""
if [ -f "$AULOS/build-win/libaulos.a" ] && [ -f "$AULOS/include/aulos.h" ]; then
    AUDIO_FLAGS_WIN="-I$AULOS/include"
    AUDIO_LIB_WIN="$AULOS/build-win/libaulos.a"
    echo "-- audio backend: aulos ($AUDIO_LIB_WIN)"
else
    FLAGS="$FLAGS -DDAI_NO_AUDIO"
    echo "-- audio backend: SKIPPED (no $AULOS/build-win/libaulos.a) - the game will be silent"
fi
ARCH="-mavx2 -mbmi -mpopcnt -mlzcnt -mf16c -mfma -mfpmath=sse"
# This compiler lays 32 byte vectors on a stack that Windows only aligns to 16.
ARCH="$ARCH -Wa,-muse-unaligned-vector-move"


mkdir -p "$OUT"
. tools/parallel.sh
# Which files belong to which part: tools/sources.txt. compile <group> [flags].
. tools/sources.sh
OBJ_DIR=$OUT

# QuickJS for the editor's behaviours: the same vendored sources as the Linux
# lib, cross-compiled ONCE - rebuilding someone else's library every run is
# how builds get slow.
QJS_WIN=${QJS_WIN:-extern/quickjs/libquickjs-win.a}
if [ ! -f "$QJS_WIN" ]; then
    echo "-- quickjs (windows, one-time)"
    for c in dtoa libregexp libunicode quickjs; do
        x86_64-w64-mingw32-gcc -O2 -std=c11 -D_GNU_SOURCE -DWIN32_LEAN_AND_MEAN \
            -Iextern/quickjs -c "extern/quickjs/$c.c" -o "$OUT/qjs_$c.o"
    done
    x86_64-w64-mingw32-ar rcs "$QJS_WIN" "$OUT/qjs_dtoa.o" "$OUT/qjs_libregexp.o" \
        "$OUT/qjs_libunicode.o" "$OUT/qjs_quickjs.o"
    echo "   ok: $QJS_WIN"
fi

# The Vulkan import library, regenerated every time so it cannot drift from the
# calls the engine makes.
echo "-- vulkan import library"
x86_64-w64-mingw32-dlltool -d thirdparty/win/vulkan-1.def -l "$OUT/libvulkan-1.a" -D vulkan-1.dll
echo "   ok: $OUT/libvulkan-1.a"

# Vulkan headers: the Linux ones are the same headers. Only the platform define
# changes which surface extension gets declared.
VKINC="$OUT/vkinc"     # per tree: a build next door copying over them breaks this one
mkdir -p "$VKINC" && cp -r /usr/include/vulkan "$VKINC/" 2>/dev/null || true
mkdir -p "$VKINC/vk_video" && cp -r /usr/include/vk_video/* "$VKINC/vk_video/" 2>/dev/null || true

echo "-- engine"
OBJS=""
# The Talos backend needs its own include path and its own mingw built library
# (tools/build_talos_win.sh). Without one, the engine is compiled with
# -DDAI_NO_TALOS and refuses DAI_PHYSICS_TALOS instead of quietly giving out
# Jolt.
TALOS_DEFS="-DDAI_NO_TALOS"
TALOS_LINK=""
if [ -f "$TALOS_WIN_LIB" ] && [ -f "$TALOS/TalC/talos.h" ]; then
    echo "-- physics backend: talos ($TALOS_WIN_LIB)"
    compile talos -I"$TALOS/TalC"
    TALOS_DEFS=""
    TALOS_LINK="$TALOS_WIN_LIB"
else
    echo "-- physics backend: talos SKIPPED (no $TALOS_WIN_LIB)"
fi
compile sim $TALOS_DEFS
compile audio $AUDIO_FLAGS_WIN
for group in document material particles model_view font ui zip hdr; do compile $group; done
# A first start is waiting for these: unpacking pictures and compressing textures.
for group in media gputex; do compile $group -O3; done
# No fused multiply-add where the same input has to give the same bits everywhere.
for group in nav daitex light light_bake; do compile $group -ffp-contract=off; done
# The define of dai_script lets the editor compile its runner only when
# scripting is actually linked.
compile script -Iextern/quickjs -ffp-contract=off
# The modelling core and its two vendored libraries (THIRD_PARTY.md).
MODEL_INC="-Ithirdparty/meshoptimizer -Ithirdparty/xatlas -DXA_MULTITHREADED=0"
compile modelling $MODEL_INC
compile human $MODEL_INC
compile motion $MODEL_INC
compile modelling_vendor $MODEL_INC
# dai_native.cpp calls dai_native_header_text(), which only exists in the
# generated file. build.sh generates it; the windows build dropped it in a
# merge and failed to link. Generate and compile it here too.
python3 tools/embed_native.py include/dai_native.h "$OUT/dai_native_header.cpp"
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c "$OUT/dai_native_header.cpp" -o "$OUT/dai_native_header.o"
OBJS="$OBJS $OUT/dai_native_header.o"
Jwait
rm -f "$OUT/libdaidalos.a"
x86_64-w64-mingw32-ar rcs "$OUT/libdaidalos.a" $OBJS
echo "   ok: $OUT/libdaidalos.a"

echo "-- editor"
OBJS=""
compile editor
compile editor_ui
Jwait
rm -f "$OUT/libdaidalos_editor.a"
x86_64-w64-mingw32-ar rcs "$OUT/libdaidalos_editor.a" $OBJS
echo "   ok: $OUT/libdaidalos_editor.a"

echo "-- renderer (vulkan, win32 surface)"
OBJS=""
VK_FLAGS="-DVK_USE_PLATFORM_WIN32_KHR -DDAI_WINDOW_WIN32 -I$VKINC"
compile render $VK_FLAGS
compile window_win32 $VK_FLAGS
# The shaders are embedded too: the shipped .exe needs NOTHING beside it.
python3 tools/embed_shaders.py shaders "$OUT/dai_shaders_embed.cpp"
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c "$OUT/dai_shaders_embed.cpp" -o "$OUT/dai_shaders_embed.o"
Jwait
rm -f "$OUT/libdaidalos_vk.a"
x86_64-w64-mingw32-ar rcs "$OUT/libdaidalos_vk.a" $OBJS "$OUT/dai_shaders_embed.o"
echo "   ok: $OUT/libdaidalos_vk.a"

if [ -d "$MNEMOSYNE/src" ]; then
    echo "-- assets (mnemosyne)"
    MOBJS=""
    for f in "$MNEMOSYNE"/src/*.cpp; do
        n=$(basename "$f" .cpp)
        $CXX -std=c++17 -O2 -I"$MNEMOSYNE/include" -c "$f" -o "$OUT/mne_$n.o"
        MOBJS="$MOBJS $OUT/mne_$n.o"
    done
    OBJS=""
    compile assets -I"$MNEMOSYNE/include"
    Jwait
    x86_64-w64-mingw32-ar rcs "$OUT/libdaidalos_assets.a" $OBJS $MOBJS
    ASSETS="$OUT/libdaidalos_assets.a"
    echo "   ok: $OUT/libdaidalos_assets.a"
else
    ASSETS=""
fi

# -static so the .exe runs on a machine with no mingw runtime beside it. The
# whole point is handing over one file.
# Four Windows libraries that origin's line had lost and that this build needs,
# each for exactly one symbol the link named out loud:
#   -lcomdlg32  GetOpenFileNameW - the editor's "open file" dialog. Its absence
#               is what broke this build after the merge, and it fails at the
#               LINK, not at the compile, so nothing before "-- programs" warns.
#   -lole32 -lwinmm -lavrt -lksuser  the audio path (Aulos/WASAPI).
# The second $OUT/libdaidalos.a is not a typo: mingw's ld resolves an archive
# once, at the position it is written, and the assets layer calls back into the
# engine after the engine has already gone past.
LIBS="$OUT/libdaidalos_editor.a $OUT/libdaidalos_vk.a $OUT/libdaidalos.a $OUT/libdaidalos_vk.a $ASSETS $OUT/libdaidalos.a \
      ${TALOS_LINK:-} ${AUDIO_LIB_WIN:-} -L$OUT -lvulkan-1 -lwinhttp -lws2_32 -lgdi32 -luser32 -lshell32 -lcomdlg32 \
      "$QJS_WIN" -lole32 -lwinmm -lavrt -lksuser -static -static-libgcc -static-libstdc++ -lpthread"

# Version block for every shipped exe (tools/build_runtime.sh links it too).
x86_64-w64-mingw32-windres -Iinclude src/win/version.rc -O coff -o "$OUT/version.o"

echo "-- programs"
for src in examples/win_smoke.cpp examples/win_keytest.cpp examples/editor_demo.cpp examples/window_demo.cpp; do
    [ -f "$src" ] || continue
    name=$(basename "$src" .cpp)
    $CXX $FLAGS $ARCH -DDAI_WITH_SCRIPT -Iinclude -Isrc -I"$VKINC" ${ASSETS:+-I$MNEMOSYNE/include} \
        "$src" "$OUT/version.o" $LIBS -o "$OUT/$name.exe"
    echo "   ok: $OUT/$name.exe"
done
# Frame times only mean something on a real GPU, and those are on Windows.
$CXX $FLAGS $ARCH -Iinclude -Isrc tools/hall/*.cpp $LIBS -o "$OUT/hall_shot.exe"
echo "   ok: $OUT/hall_shot.exe"
$CXX $FLAGS $ARCH -Iinclude tools/terrain_bench/main.cpp $LIBS -o "$OUT/terrain_bench.exe"
echo "   ok: $OUT/terrain_bench.exe"

ls -la "$OUT"/*.exe 2>/dev/null || echo "   (nothing linked)"
echo "-- ok"

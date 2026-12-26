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


mkdir -p "$OUT"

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

# physics_null is always in: dai_engine falls back to it and the linker wants
# the symbol either way. dai_audio.cpp is compiled separately below.
echo "-- engine"
CORE="dai_engine dai_constraints dai_surface dai_scene dai_scene_instances dai_input dai_doc dai_doc_text dai_doc_sync dai_doc_sync_follow dai_doc_sync_vehicle \
      dai_meshgen dai_image dai_hdr dai_deflate dai_inflate dai_json dai_gltf dai_gltf_geom \
      dai_gltf_write dai_fracture dai_particles dai_font font/cff font/cmap font/glyf font/kerning font/raster dai_svg dai_icons dai_ui dai_project dai_update dai_http dai_zip \
      dai_material dai_effects dai_environment dai_jpeg dai_thumb dai_native dai_tr dai_strings physics_null"
# dai_script needs the vendored QuickJS headers; the define lets the editor
# compile its runner only when scripting is actually linked.
CORE="$CORE dai_script"
FLAGS="$FLAGS -Iextern/quickjs"
# The Talos backend needs its own include path and its own mingw built library
# (tools/build_talos_win.sh). Without one, the engine is compiled with
# -DDAI_NO_TALOS and refuses DAI_PHYSICS_TALOS instead of quietly giving out
# Jolt.
TALOS_DEFS="-DDAI_NO_TALOS"
TALOS_LINK=""
if [ -f "$TALOS_WIN_LIB" ] && [ -f "$TALOS/TalC/talos.h" ]; then
    echo "-- physics backend: talos ($TALOS_WIN_LIB)"
    $CXX $FLAGS $ARCH -Iinclude -Isrc -I"$TALOS/TalC" -c src/physics_talos.cpp -o "$OUT/physics_talos.o"
    $CXX $FLAGS $ARCH -Iinclude -Isrc -I"$TALOS/TalC" -c src/physics_talos_vehicle.cpp -o "$OUT/physics_talos_vehicle.o"
    TALOS_DEFS=""
    TALOS_LINK="$TALOS_WIN_LIB"
    EXTRA_OBJS="$OUT/physics_talos.o $OUT/physics_talos_vehicle.o"
else
    echo "-- physics backend: talos SKIPPED (no $TALOS_WIN_LIB)"
    EXTRA_OBJS=""
fi
OBJS=""
mkdir -p "$OUT/font"
for f in $CORE; do
    $CXX $FLAGS $ARCH $TALOS_DEFS -Iinclude -Isrc -I"$VKINC" -c "src/$f.cpp" -o "$OUT/$f.o"
    OBJS="$OBJS $OUT/$f.o"
done
# dai_audio.cpp is the one file that needs the Aulos headers (or the stub
# define), so it is compiled here instead of in the CORE loop.
$CXX $FLAGS $ARCH $AUDIO_FLAGS_WIN -Iinclude -Isrc -c src/dai_audio.cpp -o "$OUT/dai_audio.o"
OBJS="$OBJS $OUT/dai_audio.o"
# dai_native.cpp calls dai_native_header_text(), which only exists in the
# generated file. build.sh generates it; the windows build dropped it in a
# merge and failed to link. Generate and compile it here too.
python3 tools/embed_native.py include/dai_native.h "$OUT/dai_native_header.cpp"
$CXX $FLAGS $ARCH -Iinclude -Isrc -c "$OUT/dai_native_header.cpp" -o "$OUT/dai_native_header.o"
OBJS="$OBJS $OUT/dai_native_header.o"
# The texture baker. No fused multiply-add, as in tools/build_texture_objs.sh.
for f in src/daitex/*.cpp; do
    o="$OUT/daitex_$(basename "$f" .cpp).o"
    $CXX $FLAGS $ARCH -ffp-contract=off -Iinclude -Isrc -c "$f" -o "$o"
    OBJS="$OBJS $o"
done
for f in src/gputex/*.cpp; do
    o="$OUT/gputex_$(basename "$f" .cpp).o"
    $CXX $FLAGS $ARCH -Iinclude -Isrc -c "$f" -o "$o"
    OBJS="$OBJS $o"
done
# The modelling core and its two vendored libraries (THIRD_PARTY.md).
MODEL_INC="-Ithirdparty/meshoptimizer -Ithirdparty/xatlas -D XA_MULTITHREADED=0"
for f in src/modelling/*.cpp thirdparty/meshoptimizer/*.cpp thirdparty/xatlas/*.cpp; do
    o="$OUT/model_$(basename "$f" .cpp).o"
    $CXX $FLAGS $ARCH -Iinclude -Isrc $MODEL_INC -c "$f" -o "$o"
    OBJS="$OBJS $o"
done
# The light of a scene and what bakes it, without fused multiply-add as well.
for f in src/light/*.cpp src/light/bake/*.cpp; do
    o="$OUT/light_$(basename "$f" .cpp).o"
    $CXX $FLAGS $ARCH -ffp-contract=off -Iinclude -Isrc -c "$f" -o "$o"
    OBJS="$OBJS $o"
done
rm -f "$OUT/libdaidalos.a"
x86_64-w64-mingw32-ar rcs "$OUT/libdaidalos.a" $OBJS $EXTRA_OBJS
echo "   ok: $OUT/libdaidalos.a"

HUD_OBJS=""
for f in src/hud/*.cpp; do
    o="$OUT/$(basename "$f" .cpp).o"
    $CXX $FLAGS $ARCH -Iinclude -Isrc -c "$f" -o "$o"
    HUD_OBJS="$HUD_OBJS $o"
done
x86_64-w64-mingw32-ar rs "$OUT/libdaidalos.a" $HUD_OBJS

echo "-- editor"
EDITOR_OBJS=""
for f in dai_editor dai_dock dai_editor_ui dai_show dai_show_sample dai_show_assign \
         dai_show_plan dai_show_check dai_show_export dai_show_ui; do
    $CXX $FLAGS $ARCH $TALOS_DEFS -Iinclude -Isrc -I"$VKINC" -c "src/$f.cpp" -o "$OUT/$f.o"
    EDITOR_OBJS="$EDITOR_OBJS $OUT/$f.o"
done
rm -f "$OUT/libdaidalos_editor.a"
x86_64-w64-mingw32-ar rcs "$OUT/libdaidalos_editor.a" $EDITOR_OBJS
echo "   ok: $OUT/libdaidalos_editor.a"

echo "-- renderer (vulkan, win32 surface)"
VKOBJS=""
# rhi_vulkan_window.cpp IS the X11 backend; win32 is its sibling, not an addition.
RHI_SOURCES=$(for f in src/rhi_vulkan*.cpp; do
    case "$f" in src/rhi_vulkan_window*) ;; *) basename "$f" .cpp;; esac
done)
PARTICLE_SOURCES=$(for f in src/particles/*.cpp; do echo "particles/$(basename "$f" .cpp)"; done)
mkdir -p "$OUT/particles"
for f in $RHI_SOURCES rhi_vulkan_window_win32 dai_terrain_lod dai_glow $PARTICLE_SOURCES; do
    $CXX $FLAGS $ARCH -DVK_USE_PLATFORM_WIN32_KHR -DDAI_WINDOW_WIN32 \
        -Iinclude -Isrc -I"$VKINC" -c "src/$f.cpp" -o "$OUT/$f.o"
    VKOBJS="$VKOBJS $OUT/$f.o"
done
# The shaders are embedded too: the shipped .exe needs NOTHING beside it.
python3 tools/embed_shaders.py shaders "$OUT/dai_shaders_embed.cpp"
$CXX $FLAGS $ARCH -Iinclude -Isrc -c "$OUT/dai_shaders_embed.cpp" -o "$OUT/dai_shaders_embed.o"
VKOBJS="$VKOBJS $OUT/dai_shaders_embed.o"
x86_64-w64-mingw32-ar rcs "$OUT/libdaidalos_vk.a" $VKOBJS
echo "   ok: $OUT/libdaidalos_vk.a"

if [ -d "$MNEMOSYNE/src" ]; then
    echo "-- assets (mnemosyne)"
    MOBJS=""
    for f in "$MNEMOSYNE"/src/*.cpp; do
        n=$(basename "$f" .cpp)
        $CXX -std=c++17 -O2 -I"$MNEMOSYNE/include" -c "$f" -o "$OUT/mne_$n.o"
        MOBJS="$MOBJS $OUT/mne_$n.o"
    done
    $CXX $FLAGS $ARCH -Iinclude -Isrc -I"$MNEMOSYNE/include" -c src/dai_assets.cpp -o "$OUT/dai_assets.o"
    x86_64-w64-mingw32-ar rcs "$OUT/libdaidalos_assets.a" "$OUT/dai_assets.o" $MOBJS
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
      ${TALOS_LINK:-} ${AUDIO_LIB_WIN:-} -L$OUT -lvulkan-1 -lwinhttp -lgdi32 -luser32 -lshell32 -lcomdlg32 \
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

#!/usr/bin/env bash
# Daidalos build.
#
#   ./build.sh            engine + physics backends + renderer + tests + examples
#   ./build.sh noaudio    build without Aulos
#
# The interesting part is the "leak test": dai_engine.cpp is compiled WITHOUT
# the Talos include path. If a Talos header ever sneaks into the engine core,
# this build fails - which is the whole point of dai_physics.hpp.
set -euo pipefail
cd "$(dirname "$0")"

# The font loader and its parts, compiled into several targets.
FONT_SRC="src/dai_font.cpp src/font/*.cpp"

# The whole build, on the terminal AND in build/last_run.log. RUN.md quotes
# lines out of a run - "ok: N checks, 0 failures" from the drone show suite,
# the scaling table, the screenshot tool's own log - and a quoted number that
# nobody can go back and re-read is a number that ages into a claim. The log is
# TRUNCATED here and appended to by tools/run_tests.sh, so the file holds the
# two commands in the order RUN.md documents them.
#
# Re-run through `tee` rather than redirected into a process substitution: the
# exit code has to survive (a broken build must stay broken), and a background
# tee can lose the last lines - which are the ones that say whether it worked.
if [ "${DAI_RUN_LOG:-}" != "1" ]; then
    mkdir -p build
    echo "=== ./build.sh $* $(date -u '+%Y-%m-%dT%H:%M:%SZ') ===" > build/last_run.log
    DAI_RUN_LOG=1 "$0" "$@" 2>&1 | tee -a build/last_run.log
    exit "${PIPESTATUS[0]}"
fi

# Why every "compile, then run" below is two statements and never
# `g++ ... && ./build/x`: under `set -e` a command on the LEFT of an AND-list is
# exempt from errexit, so that shape turns a compiler error into a silent skip -
# the build prints "-- ok" and the test that "passed" was yesterday's binary.
# That is exactly how this checkout spent a round with a drone show suite that
# had not compiled since the day before. Two statements: the compile fails, the
# build stops.
# Sibling repositories. Default: checked out next to this one
# (../talos, ../aulos, ../mnemosyne); override with the environment.
TALOS=${TALOS:-$PWD/../talos}
AULOS=${AULOS:-$PWD/../aulos}
MNEMOSYNE=${MNEMOSYNE:-$PWD/../mnemosyne}

ARCH="-mavx2 -mbmi -mpopcnt -mlzcnt -mf16c -mfma -mfpmath=sse"
FLAGS="-std=c++17 -O3 -fno-rtti -fno-exceptions -ffp-contract=fast -pthread -Wall -Wno-unused-parameter"

# ccache in front of the compiler. Measured 19.09.2026: the same translation
# unit is 2.38 s cold and 0.00 s on a cache hit, so a branch switch and back -
# exactly what an agent does between iterations - costs nothing instead of six
# minutes. It only ever helps: a miss adds ~0.2 s. Note it can only cache
# COMPILES; the ~50 calls below that compile and link in one go are helped by
# the parallelism, not by the cache.
CXX="${CXX:-g++}"
command -v ccache >/dev/null 2>&1 && CXX="ccache $CXX"

# J / Jwait: run the compiler calls of a section at the same time and wait
# wherever an artefact is consumed. See tools/parallel.sh for why this and not
# a generated ninja file.
. "$(dirname "$0")/tools/parallel.sh"

AUDIO_FLAGS="-I$AULOS/include"
AUDIO_LIB="$AULOS/build/libaulos.a"
if [ "${1:-}" = "noaudio" ] || [ ! -f "$AULOS/build/libaulos.a" ]; then
Jwait
    echo "-- building WITHOUT audio"
    AUDIO_FLAGS="-DDAI_NO_AUDIO"
    AUDIO_LIB=""
fi

mkdir -p build

Jwait
echo "-- physics backend availability"
# Deciding this BEFORE the engine core is compiled, because dai_engine.cpp is
# what refuses DAI_PHYSICS_TALOS when the backend was not linked in.
if [ -f "$TALOS/TalC/talos.h" ] && [ -f "$TALOS/build/libtalos.a" ]; then
    ENGINE_DEFS=""
else
    ENGINE_DEFS="-DDAI_NO_TALOS"
fi

Jwait
echo "-- engine core (no Talos include path - this is the leak test)"
J $CXX $FLAGS $ARCH $ENGINE_DEFS -Iinclude -Isrc -c src/dai_engine.cpp -o build/dai_engine.o
J $CXX $FLAGS $ARCH -Iinclude -c src/dai_surface.cpp -o build/dai_surface.o
J $CXX $FLAGS $ARCH $ENGINE_DEFS -Iinclude -Isrc -c src/dai_constraints.cpp -o build/dai_constraints.o

Jwait
echo "-- physics backend: null"
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/physics_null.cpp -o build/physics_null.o

Jwait
# Real backend: Talos through its C API. Optional the same way audio is
# - without it the engine still builds and DAI_PHYSICS_TALOS is refused rather
# than silently answered by another backend.
TALOS_OBJ=""
TALOS_LIB=""
if [ -f "$TALOS/TalC/talos.h" ] && [ -f "$TALOS/build/libtalos.a" ]; then
Jwait
    echo "-- physics backend: talos ($TALOS)"
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -I"$TALOS/TalC" -c src/physics_talos.cpp -o build/physics_talos.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -I"$TALOS/TalC" -c src/physics_talos_vehicle.cpp -o build/physics_talos_vehicle.o
    TALOS_OBJ="build/physics_talos.o build/physics_talos_vehicle.o"
    TALOS_LIB="$TALOS/build/libtalos.a"
else
Jwait
    echo "-- physics backend: talos SKIPPED (no $TALOS/build/libtalos.a - run talos/build.sh)"
fi

Jwait
echo "-- audio"
J $CXX $FLAGS $ARCH $AUDIO_FLAGS -Iinclude -Isrc -c src/dai_audio.cpp -o build/dai_audio.o

Jwait
echo "-- scene layer"
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_scene.cpp -o build/dai_scene.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_scene_instances.cpp -o build/dai_scene_instances.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_input.cpp -o build/dai_input.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_editor.cpp -o build/dai_editor.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_dock.cpp -o build/dai_dock.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_project.cpp -o build/dai_project.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_material.cpp -o build/dai_material.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_effects.cpp -o build/dai_effects.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_environment.cpp -o build/dai_environment.o
for f in nav_solid nav_grid nav_search nav_world nav_paint; do
    J $CXX $FLAGS $ARCH -ffp-contract=off -Iinclude -Isrc -c src/nav/$f.cpp -o build/$f.o
done

# The drone show pipeline. Arithmetic on points and time: no renderer, no
# window, no physics backend - which is why it sits in the plain archive next
# to the engine and why build/test_droneshow runs on a machine with no GPU.
# The panels that drive it are a different file and live with the editor UI.
Jwait
echo "-- drone show (sampling, assignment, layering, validation, export)"
for f in dai_show dai_show_sample dai_show_assign dai_show_plan dai_show_check dai_show_export dai_zip; do
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c "src/$f.cpp" -o "build/$f.o"
done

Jwait
echo "-- scene document (editor truth: stable ids, generic undo)"
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_doc.cpp -o build/dai_doc.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_doc_text.cpp -o build/dai_doc_text.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_doc_sync.cpp -o build/dai_doc_sync.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_doc_sync_follow.cpp -o build/dai_doc_sync_follow.o
J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_doc_sync_vehicle.cpp -o build/dai_doc_sync_vehicle.o
Jwait

# The texture baker goes into two archives, so its objects come first.
CXX="$CXX" FLAGS="$FLAGS" ARCH="$ARCH" bash tools/build_texture_objs.sh

# THREE layers. The core is what a game and an agent link; the editor is a
# separate archive on top that nothing below it may know about
# (tools/check_core_headless.sh). Removed first: `ar` keeps old members.
rm -f build/libdaidalos.a build/libdaidalos_vk.a build/libdaidalos_editor.a
ar rcs build/libdaidalos.a build/dai_engine.o build/dai_constraints.o build/dai_surface.o build/physics_null.o ${TALOS_OBJ} \
       build/dai_audio.o build/dai_scene.o build/dai_scene_instances.o build/dai_input.o \
       build/dai_doc.o build/dai_doc_text.o build/dai_doc_sync.o build/dai_doc_sync_follow.o build/dai_doc_sync_vehicle.o build/dai_project.o \
       build/dai_material.o build/dai_effects.o build/dai_environment.o \
       build/nav_solid.o build/nav_grid.o build/nav_search.o build/nav_world.o build/nav_paint.o
ar rcs build/libdaidalos_editor.a build/dai_editor.o build/dai_dock.o \
       build/dai_show.o build/dai_show_sample.o build/dai_show_assign.o \
       build/dai_show_plan.o build/dai_show_check.o build/dai_show_export.o build/dai_zip.o

Jwait
echo "-- shaders"
if command -v glslangValidator >/dev/null 2>&1; then
    # A failed shader compile used to leave the previous .spv in place, so the
    # renderer silently kept running the OLD shader - which cost an afternoon
    # of "why do the lights do nothing". Fail loudly instead.
    # post.* are the post processing chain (src/rhi_vulkan_post.cpp). They go
    # through the same loop as everything else so that a broken post shader
    # stops the build here rather than at the first frame that switches the
    # chain on - which could be weeks later.
    # Every shader in the folder: a hand kept list once left lines.* out, which
    # only a fresh checkout noticed (the renderer then finds no SPIR-V).
    for s in shaders/*.vert shaders/*.frag; do
        s=${s#shaders/}
        if ! glslangValidator -V "shaders/$s" -o "shaders/$s.spv.new" >build/glsl_$s.log 2>&1; then
            echo "   !! shader $s failed to compile:"; sed -n '1,12p' build/glsl_$s.log; exit 1
        fi
        mv "shaders/$s.spv.new" "shaders/$s.spv"
    done
else
    echo "   glslangValidator missing - using the .spv files already in shaders/"
fi

VK_OK=0
if [ -f /usr/include/vulkan/vulkan.h ]; then
Jwait
    echo "-- renderer: vulkan 1.3"
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_terrain_lod.cpp -o build/dai_terrain_lod.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_glow.cpp -o build/dai_glow.o
    # Every renderer source except the window backends, of which one is chosen
    # below. build_win.sh and CMakeLists.txt collect them the same way.
    RHI_OBJS=""
    for f in src/rhi_vulkan*.cpp; do
        case "$f" in src/rhi_vulkan_window*) continue;; esac
        o="build/$(basename "$f" .cpp).o"
        J $CXX $FLAGS $ARCH -Iinclude -Isrc -c "$f" -o "$o"
        RHI_OBJS="$RHI_OBJS $o"
    done
    # Window backend: DAI_WINDOW=x11|wayland|none (default: x11 if available).
    # Exactly one is linked - they define the same four entry points, which is
    # the same "one .cpp per platform" rule the renderer itself follows.
    WINDOW_OBJ=""
    X11_LIB=""
    DAI_WINDOW=${DAI_WINDOW:-auto}
    if [ "$DAI_WINDOW" = "auto" ]; then
        if [ -f /usr/include/X11/Xlib.h ]; then DAI_WINDOW=x11; else DAI_WINDOW=none; fi
    fi
    case "$DAI_WINDOW" in
    x11)
Jwait
        echo "-- window backend: X11"
        J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/rhi_vulkan_window.cpp -o build/rhi_vulkan_window.o
        WINDOW_OBJ=build/rhi_vulkan_window.o
        X11_LIB="-lX11"
        ;;
    wayland)
Jwait
        echo "-- window backend: Wayland"
        gcc $ARCH -O2 -Iinclude -Isrc -c src/generated/xdg-shell-protocol.c -o build/xdg-shell-protocol.o
        J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/rhi_vulkan_window_wayland.cpp -o build/rhi_vulkan_window.o
        WINDOW_OBJ="build/rhi_vulkan_window.o build/xdg-shell-protocol.o"
        X11_LIB="-lwayland-client"
        ;;
    win32)
        # Cross compiled with mingw-w64 to prove it BUILDS; it has not been run
        # on Windows from here. Produces an object file, not a linked binary.
Jwait
        echo "-- window backend: win32 (cross compile check only)"
        mkdir -p build/vkinc && cp -r /usr/include/vulkan build/vkinc/ 2>/dev/null || true
Jwait
        x86_64-w64-mingw32-g++ -std=c++17 -O2 -fno-rtti -fno-exceptions \
            -Iinclude -Isrc -Ibuild/vkinc -c src/rhi_vulkan_window_win32.cpp -o build/rhi_vulkan_window_win32.o
        # The updater's Windows half (the rename trick) and WinHTTP are only
        # compiled on this path, so check it here rather than discover it on
        # the first Windows build.
Jwait
        x86_64-w64-mingw32-g++ -std=c++17 -O2 -fno-rtti -fno-exceptions \
            -Iinclude -Isrc -c src/dai_update.cpp -o build/dai_update_win32.o
        x86_64-w64-mingw32-g++ -std=c++17 -O2 -fno-rtti -fno-exceptions \
            -Iinclude -Isrc -c src/dai_http.cpp -o build/dai_http_win32.o
        echo "   ok: build/rhi_vulkan_window_win32.o, build/dai_update_win32.o"
        ;;
    *)
Jwait
        echo "-- window backend: none (headless only)"
        ;;
    esac
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_meshgen.cpp      -o build/dai_meshgen.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_image.cpp        -o build/dai_image.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_deflate.cpp      -o build/dai_deflate.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_inflate.cpp      -o build/dai_inflate.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_jpeg.cpp         -o build/dai_jpeg.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_json.cpp         -o build/dai_json.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_gltf.cpp         -o build/dai_gltf.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_gltf_geom.cpp    -o build/dai_gltf_geom.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_fracture.cpp     -o build/dai_fracture.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_gltf_write.cpp   -o build/dai_gltf_write.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_particles.cpp    -o build/dai_particles.o
    for f in $FONT_SRC; do J $CXX $FLAGS $ARCH -Iinclude -Isrc -c $f -o build/font_$(basename $f .cpp).o; done
    # Vector icons: the SVG rasteriser and the atlas it packs. Same reasoning
    # as the TrueType loader next to it - a few hundred lines instead of a
    # dependency, and icons that are sharp at whatever size the display wants.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_svg.cpp           -o build/dai_svg.o
    # Asset thumbnails: a mesh rasterised into a 64 px icon. No GPU on
    # purpose - see include/dai_thumb.h - so it sits with the other things
    # that turn data into pixels rather than with the renderer.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_thumb.cpp         -o build/dai_thumb.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_icons.cpp         -o build/dai_icons.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_ui.cpp            -o build/dai_ui.o
    # The in-game HUD: engine side, the editor only calls it.
    HUD_OBJS=""
    for f in src/hud/*.cpp; do
        o="build/$(basename "$f" .cpp).o"
        J $CXX $FLAGS $ARCH -Iinclude -Isrc -c "$f" -o "$o"
        HUD_OBJS="$HUD_OBJS $o"
    done
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_update.cpp       -o build/dai_update.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_http.cpp         -o build/dai_http.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_editor_ui.cpp     -o build/dai_editor_ui.o
    # The drone show panels. With the editor UI rather than with the pipeline,
    # because this is the one file that knows about both dai_show and dai_ui -
    # the same split dai_editor / dai_editor_ui exists for.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_show_ui.cpp       -o build/dai_show_ui.o
    # Native (C++) behaviours: compiles a .cpp in the project to a shared
    # library and dlopen()s it. Lives with the editor because only the editor
    # has a compiler on hand and a reason to rebuild while running.
Jwait
    python3 tools/embed_native.py include/dai_native.h build/dai_native_header.cpp
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_native.cpp        -o build/dai_native.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_tr.cpp            -o build/dai_tr.o
    # The GAME's string tables (dai_strings) - not the editor's own (dai_tr).
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c src/dai_strings.cpp       -o build/dai_strings.o
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c build/dai_native_header.cpp -o build/dai_native_header.o
    # The shaders are also linked IN - the editor runs as one file anywhere,
    # and a shaders/ dir (or DAI_SHADER_DIR) still overrides when present.
Jwait
    python3 tools/embed_shaders.py shaders build/dai_shaders_embed.cpp
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c build/dai_shaders_embed.cpp -o build/dai_shaders_embed.o
Jwait
    rm -f build/libdaidalos_vk.a
    ar rcs build/libdaidalos_vk.a $RHI_OBJS build/textures/*.o \
           build/dai_terrain_lod.o build/dai_glow.o \
           build/dai_shaders_embed.o \
           $WINDOW_OBJ build/dai_meshgen.o build/dai_image.o build/dai_deflate.o build/dai_inflate.o build/dai_jpeg.o build/dai_json.o \
           build/dai_gltf.o build/dai_gltf_geom.o build/dai_gltf_write.o build/dai_fracture.o build/dai_particles.o build/font_*.o build/dai_svg.o build/dai_icons.o build/dai_thumb.o build/dai_ui.o build/dai_update.o build/dai_http.o $HUD_OBJS \
           build/dai_native.o build/dai_native_header.o build/dai_tr.o \
           build/dai_strings.o
    ar rs build/libdaidalos_editor.a build/dai_editor_ui.o build/dai_show_ui.o
    VK_OK=1
else
Jwait
    echo "-- renderer: skipped (no vulkan headers)"
fi

# ---- asset layer: Mnemosyne (where bytes come from) + glTF (what they mean)
#
# Optional the same way audio is: without it the engine still builds, scenes
# still save their asset paths, and nothing resolves them. Mnemosyne is
# compiled with ITS flags, not ours - it is a separate library with a C API,
# and forcing -fno-exceptions on someone else's std::vector is not our call.
ASSETS_LIB=""
if [ "$VK_OK" = "1" ] && [ -f "$MNEMOSYNE/include/mnemosyne.h" ]; then
Jwait
    echo "-- assets: Mnemosyne + glTF ($MNEMOSYNE)"
    MNE_FLAGS="-std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -pthread"
    for f in mne_path mne_vfs mne_pack mne_registry; do
        J $CXX $MNE_FLAGS -I"$MNEMOSYNE/include" -I"$MNEMOSYNE/src" -c "$MNEMOSYNE/src/$f.cpp" -o "build/$f.o"
    done
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -I"$MNEMOSYNE/include" -c src/dai_assets.cpp -o build/dai_assets.o
Jwait
    ar rcs build/libdaidalos_assets.a build/dai_assets.o \
           build/mne_path.o build/mne_vfs.o build/mne_pack.o build/mne_registry.o
    ASSETS_LIB="build/libdaidalos_assets.a"
else
Jwait
    echo "-- assets: skipped (no Mnemosyne at $MNEMOSYNE)"
fi

LIBS="build/libdaidalos.a $AUDIO_LIB ${TALOS_LIB:-} -lpthread -lm"
VKLIBS="build/libdaidalos_vk.a build/libdaidalos.a build/libdaidalos_vk.a $AUDIO_LIB ${TALOS_LIB:-} -lvulkan ${X11_LIB:-} -lpthread -lm"
# Only editor tests and editor programs link these two.
ELIBS="build/libdaidalos_editor.a $LIBS"
EVKLIBS="build/libdaidalos_editor.a $VKLIBS"

# --- backend leak tests -------------------------------------------------
# Same idea as the physics one, for the renderer: the RHI must be swappable for
# D3D12/Metal/an emitter into someone else's engine by replacing rhi_*.cpp.
Jwait
echo "-- leak test: no talos.h outside src/physics_talos*"
if grep -l "talos\.h\|tal_world\|tal_body_id" src/*.cpp src/*.hpp include/*.h 2>/dev/null | grep -v "^src/physics_talos"; then
    echo "   !! a Talos type escaped the backend (files listed above)"; exit 1
fi
Jwait
echo "-- leak test: no Vulkan outside src/rhi_vulkan*"
if grep -l "vulkan/vulkan.h\|VkDevice\|vkCmd" src/*.cpp src/*.hpp include/*.h 2>/dev/null | grep -v "^src/rhi_vulkan"; then
    echo "   !! a Vulkan type escaped the backend (files listed above)"; exit 1
fi
Jwait
if [ "$VK_OK" = "1" ]; then
    echo "-- leak test: the Windows import list has every Vulkan call"
    # a missing name only shows up when build_win.sh fails to link
    MISSING=$(comm -23 \
        <(comm -12 <(grep -ohE "VKAPI_CALL vk[A-Za-z0-9]+" /usr/include/vulkan/vulkan_core.h | awk '{print $2}' | sort -u) \
                   <(grep -ohE "\bvk[A-Z][A-Za-z0-9]*" src/*.cpp src/*.hpp | sort -u)) \
        <(grep "^vk" thirdparty/win/vulkan-1.def | sort -u))
    if [ -n "$MISSING" ]; then
        echo "   !! run tools/make_vulkan_def.sh, missing: $MISSING"; exit 1
    fi
fi
Jwait
echo "-- leak test: the renderer never reads mapped GPU memory"
if grep -nE "\(const [A-Za-z0-9_]+ ?\*\)[^;]*mapped" src/rhi_vulkan*.cpp; then
    echo "   !! mapped memory is often uncached, read the CPU copy (lines above)"; exit 1
fi
Jwait
echo "-- leak test: mapped GPU memory is written in one place per kind, never read"
# Every host buffer goes through these; a mapping anywhere else would neither be
# doubled for the two frames in flight nor have a CPU copy to read.
if grep -nE "vkMapMemory|memcpy\([^,]*, *[^,]*mapped" src/rhi_vulkan*.cpp | grep -vE "src/rhi_vulkan_resources\.cpp"; then
    echo "   !! map in vk_make_buffer, read back with vk_read_buffer (lines above)"; exit 1
fi
Jwait
echo "-- leak test: the host waits for the GPU only where the frames are counted"
if grep -nE "vkQueueSubmit|vkWaitForFences" src/rhi_vulkan*.cpp | grep -vE "src/rhi_vulkan_(frames|present|image)\.cpp"; then
    echo "   !! submit through vk_frame_submit, wait with vk_frames_wait (lines above)"; exit 1
fi
Jwait
echo "-- leak test: a build keeps its files in its own tree"
# Two trees built at once overwrote each other's headers in /tmp.
if grep -nE "(-o|>|-p|=) ?/tmp/" build*.sh tools/build_runtime.sh; then
    echo "   !! use build/ or build-win/ (lines above)"; exit 1
fi
Jwait
echo "-- leak test: lamps are laid out in shaders/include/lamps.glsl only"
if grep -lE "set = 0, binding = 3\)" shaders/*.vert shaders/*.frag shaders/include/*.glsl | grep -v "^shaders/include/lamps.glsl"; then
    echo "   !! a second copy of GpuLight goes wrong with the next change (files listed above)"; exit 1
fi
Jwait
echo "-- leak test: tone mapping only in shaders/tonemap.frag"
if grep -lE "\baces|tonemap|2\.2\)" shaders/*.vert shaders/*.frag shaders/include/*.glsl | grep -v "^shaders/tonemap.frag"; then
    echo "   !! tone mapping or gamma outside the output pass (files listed above)"; exit 1
fi
Jwait
echo "-- leak test: engine + scene link without a renderer"
cat > build/_norender.cpp <<'EOT'
#include "daidalos.h"
#include "dai_scene.h"
int main() {
    dai_config c{}; dai_world *w = nullptr;
    if (dai_create(&c, &w) != DAI_OK) return 1;
    dai_scene *s = dai_scene_create(w);
    dai_entity_desc d = dai_entity_desc_default();
    d.body.shape = DAI_SHAPE_SPHERE; d.body.motion = DAI_DYNAMIC; d.body.half_extent = { 1,0,0 };
    dai_scene_spawn(s, &d);
    dai_step(w);
    dai_render_instance inst[8];
    uint32_t n = dai_scene_instances(s, inst, 8, 0.0f);
    dai_scene_destroy(s); dai_destroy(w);
    return n == 1 ? 0 : 2;
}
EOT
J $CXX $FLAGS $ARCH -Iinclude build/_norender.cpp $LIBS -o build/_norender    # note: no -lvulkan
Jwait
./build/_norender || { echo "   !! scene layer cannot run without a renderer"; exit 1; }
rm -f build/_norender build/_norender.cpp

# Scripting is optional: it is the only part that needs a vendored library
QJS=extern/quickjs
if [ -f "$QJS/libquickjs.a" ]; then
Jwait
    echo "-- scripting: quickjs"
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -I"$QJS" -c src/dai_script.cpp -o build/dai_script.o
    SCRIPT_LIB="build/dai_script.o $QJS/libquickjs.a"
else
Jwait
    echo "-- scripting: skipped (extern/quickjs not built)"
    SCRIPT_LIB=""
fi

Jwait
echo "-- tests"
J $CXX $FLAGS $ARCH -Iinclude tests/test_daidalos.cpp $LIBS -o build/test_daidalos
J $CXX $FLAGS $ARCH -Iinclude tests/test_surfaces.cpp $LIBS -o build/test_surfaces
J $CXX $FLAGS $ARCH -Iinclude tests/test_vehicle.cpp $LIBS -o build/test_vehicle
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_image.cpp src/dai_inflate.cpp src/dai_jpeg.cpp -o build/test_image
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_deflate.cpp src/dai_image.cpp src/dai_deflate.cpp src/dai_inflate.cpp src/dai_jpeg.cpp -o build/test_deflate
J $CXX $FLAGS $ARCH -Iinclude tests/test_merge.cpp $LIBS -o build/test_merge
J $CXX $FLAGS $ARCH -Iinclude tests/test_save.cpp $LIBS -o build/test_save
J $CXX $FLAGS $ARCH -Iinclude tests/test_input.cpp $LIBS -o build/test_input
J $CXX $FLAGS $ARCH -Iinclude tests/test_nav.cpp $LIBS -o build/test_nav
J $CXX $FLAGS $ARCH -Isrc/game tests/test_gamepad.cpp src/game/gamepad{,_xinput,_evdev}.cpp -o build/test_gamepad

# The modelling core is its own archive and its test links nothing else: the
# moment it needs the renderer or the editor, this link fails.
Jwait
echo "-- modelling core"
CXX="$CXX" FLAGS="$FLAGS" ARCH="$ARCH" bash tools/build_model_lib.sh
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling.cpp build/libdaidalos_model.a -o build/test_modelling
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_forms.cpp build/libdaidalos_model.a -o build/test_modelling_forms
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_foliage.cpp build/libdaidalos_model.a -o build/test_modelling_foliage
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_soft.cpp build/libdaidalos_model.a -o build/test_modelling_soft
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_motion.cpp build/libdaidalos_model.a -o build/test_modelling_motion
J $CXX $FLAGS $ARCH -ffp-contract=off -Iinclude -Isrc tests/test_light_bake.cpp build/libdaidalos_model.a -o build/test_light_bake
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_daitex.cpp build/libdaidalos_model.a -o build/test_daitex
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_daitex_surfaces.cpp build/libdaidalos_model.a -o build/test_daitex_surfaces
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_daitex_pictures.cpp build/libdaidalos_model.a -o build/test_daitex_pictures
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_gputex.cpp build/libdaidalos_model.a -o build/test_gputex
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_assetlib.cpp build/libdaidalos_model.a -o build/test_assetlib
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_assetlib_models.cpp build/libdaidalos_model.a -o build/test_assetlib_models
J $CXX $FLAGS $ARCH -Iinclude tests/test_editor.cpp $ELIBS -o build/test_editor
# Four bugs that were all the same question asked badly - "where is this object,
# really". Run here rather than merely built: three of the four are measurements
# (penetration depth, drag distance, roll distance) that a change to the physics
# settings or the sync layer can move without breaking anything that compiles.
J $CXX $FLAGS $ARCH -Iinclude tests/test_editor_live.cpp $ELIBS -o build/test_editor_live
Jwait
./build/test_editor_live
J $CXX $FLAGS $ARCH -Iinclude tests/test_doc.cpp $LIBS -o build/test_doc
J $CXX $FLAGS $ARCH -Iinclude tests/test_play.cpp $ELIBS -o build/test_play
J $CXX $FLAGS $ARCH -Iinclude tests/test_cam.cpp $ELIBS -o build/test_cam
if [ -n "${TALOS_LIB:-}" ]; then
    # The second real backend, held to the same claims as the first.
    J $CXX $FLAGS $ARCH -Iinclude tests/test_talos.cpp $LIBS -o build/test_talos
fi
if [ -n "$SCRIPT_LIB" ] && [ "$VK_OK" = "1" ]; then
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -Iextern/quickjs tests/test_script.cpp $SCRIPT_LIB $VKLIBS -o build/test_script
    # The object model behaviours are written against - self.transform.position.x
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -Iextern/quickjs tests/test_objmodel.cpp $SCRIPT_LIB $VKLIBS -o build/test_objmodel
    # scene.spawn()/scene.destroy() over a REAL document, through the same
    # include/dai_spawn_host.inl the editor and the shipped game include.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -Iextern/quickjs tests/test_spawn.cpp $SCRIPT_LIB $VKLIBS -o build/test_spawn
    # And the C++ example has to keep compiling: it is documentation that runs.
    J $CXX $FLAGS $ARCH -Iinclude -shared -fPIC examples/scripts/PlayerController.cpp -o build/_playercontroller_check.so
    rm -f build/_playercontroller_check.so
    # The component classes, compiled the way the editor compiles a behaviour:
    # against dai_native.h and nothing else. This is the C++ half of the object
    # model, and a header that only compiles inside the engine is a header that
    # does not work.
    J $CXX $FLAGS $ARCH -Iinclude -shared -fPIC examples/scripts/LampFlicker.cpp -o build/_lampflicker_check.so
    rm -f build/_lampflicker_check.so
fi
# The drone show, end to end. Five sources into one binary (see
# tests/droneshow_cases.hpp for why), and RUN here rather than merely built:
# the determinism check and the scaling table are the two claims this feature
# is sold on, and a claim that is only compiled is not a claim.
#
# The full run, WITHOUT "quick": the 10,000 drone row is the one that would
# expose an O(n^2) tick or an O(n^3) assignment, it asserts its own growth
# against the 1,000 drone row, and it costs about ten seconds. A scaling
# promise that the build skips is a scaling promise nobody is keeping.
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_droneshow.cpp \
    tests/droneshow_cases_sample.cpp tests/droneshow_cases_assign.cpp \
    tests/droneshow_cases_plan.cpp tests/droneshow_cases_io.cpp tests/droneshow_cases_edit.cpp \
    $ELIBS -o build/test_droneshow
Jwait
./build/test_droneshow
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_font.cpp $FONT_SRC -o build/test_font
# The SVG rasteriser: no renderer, no font, no window - it turns text into
# coverage, so the test reads the coverage back.
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_svg.cpp src/dai_svg.cpp src/dai_icons.cpp \
    -o build/test_svg
Jwait
./build/test_svg
# Thumbnails are arithmetic on triangles: no renderer, no window, and the
# checks read the pixels back. Run here rather than merely built.
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_thumb.cpp src/dai_thumb.cpp \
    -o build/test_thumb
# The film file: parser, curves and averaging, without a renderer.
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_land.cpp src/land/{heightmap,scatter_rules,sky_stops}.cpp \
    src/game/glow_plate.cpp src/dai_{image,deflate,inflate,jpeg}.cpp $LIBS -o build/test_land
J $CXX $FLAGS $ARCH -Iinclude -Isrc -Isrc/film tests/test_film.cpp \
    src/film/{words,time_value,parse,parse_tracks,parse_media,parse_video,curve,pixels,video_time,display_size}.cpp \
    src/film/title/parse_title.cpp -o build/test_film
# Titles: layout, painting and what film.check says about them.
J $CXX $FLAGS $ARCH -Iinclude -Isrc -Isrc/film tests/test_titles.cpp \
    src/film/{words,time_value,parse,parse_tracks,parse_media,parse_video,curve,pixels,check_titles}.cpp \
    src/film/title/{parse_title,font_cache,layout,motion,mask,paint}.cpp $FONT_SRC -o build/test_titles
Jwait
./build/test_thumb
if [ "$VK_OK" = "1" ]; then
    J $CXX $FLAGS $ARCH -Iinclude tests/test_render_visual.cpp $VKLIBS -o build/test_render_visual
    # Post processing, measured rather than admired: the chain off has to be
    # bit identical, the bloom has to widen a spot, the grain has to depend on
    # the frame counter and nothing else. Run here rather than merely built -
    # it needs a device, and this block only runs when there is one.
    J $CXX $FLAGS $ARCH -Iinclude tests/test_postfx.cpp $VKLIBS -o build/test_postfx
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_lod.cpp $VKLIBS -o build/test_lod
    J $CXX $FLAGS $ARCH -Iinclude tests/test_hdr.cpp $VKLIBS -o build/test_hdr
    J $CXX $FLAGS $ARCH -Iinclude tests/test_effects.cpp $VKLIBS -o build/test_effects
    J $CXX $FLAGS $ARCH -Iinclude tests/test_baked_light.cpp $VKLIBS -o build/test_baked_light
    J $CXX $FLAGS $ARCH -Iinclude tests/test_reflection_probes.cpp $VKLIBS -o build/test_reflection_probes
    J $CXX $FLAGS $ARCH -Iinclude tests/test_rays.cpp $VKLIBS -o build/test_rays
    J $CXX $FLAGS $ARCH -Iinclude tests/test_area_lamps.cpp $VKLIBS -o build/test_area_lamps
    J $CXX $FLAGS $ARCH -Iinclude tests/test_glass.cpp $VKLIBS -o build/test_glass
    J $CXX $FLAGS $ARCH -Iinclude tests/test_glow.cpp $VKLIBS -o build/test_glow
    J $CXX $FLAGS $ARCH -Iinclude tests/test_landscape.cpp $VKLIBS -o build/test_landscape
    J $CXX $FLAGS $ARCH -Iinclude tests/test_bloom.cpp $VKLIBS -o build/test_bloom
    J $CXX $FLAGS $ARCH -Iinclude tests/test_fog.cpp $VKLIBS -o build/test_fog
    J $CXX $FLAGS $ARCH -Iinclude tests/test_weather.cpp $VKLIBS -o build/test_weather
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_sky.cpp build/libdaidalos_model.a $VKLIBS -o build/test_sky
    J $CXX $FLAGS $ARCH -Iinclude tests/test_normal_map.cpp $VKLIBS -o build/test_normal_map
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_texture_memory.cpp $VKLIBS -o build/test_texture_memory
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_surface_detail.cpp $VKLIBS -o build/test_surface_detail
    J $CXX $FLAGS $ARCH -Iinclude tests/test_terrain.cpp $VKLIBS -o build/test_terrain
    J $CXX $FLAGS $ARCH -Iinclude tests/test_water.cpp $VKLIBS -o build/test_water
    J $CXX $FLAGS $ARCH -Iinclude tests/test_lod_fade.cpp $VKLIBS -o build/test_lod_fade
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_scatter.cpp src/land/{far_card,card_drawing}.cpp $VKLIBS -o build/test_scatter
    # Cheap and load bearing: dai_key must stay bit identical to the X11
    # keysyms it is defined as, or the X11 backend silently stops matching.
    J $CXX $FLAGS $ARCH -Iinclude tests/test_keys.cpp -o build/test_keys
Jwait
    ./build/test_keys
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_strings.cpp src/dai_strings.cpp -o build/test_strings
# Degrees <-> quaternion, the conversion the inspector and every level script
# share since include/dai_euler.h exists. Header only, so it costs nothing.
J $CXX $FLAGS $ARCH -Iinclude tests/test_euler.cpp -o build/test_euler
Jwait
./build/test_euler
# The HUD, measured through the draw list: no GPU, no window, real coordinates.
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_hud.cpp src/dai_ui.cpp $FONT_SRC \
    src/dai_svg.cpp src/dai_icons.cpp src/dai_tr.cpp src/dai_strings.cpp \
    src/dai_editor_ui.cpp src/dai_dock.cpp src/dai_show_ui.cpp src/hud/*.cpp \
    build/libdaidalos_model.a $ELIBS -o build/test_hud
    # Looks at the pixels: text that covers ~100%% of its own box is boxes, not
    # glyphs, which is how a broken font binding hid for so long.
    J $CXX $FLAGS $ARCH -Iinclude tests/test_ui_text.cpp $VKLIBS -o build/test_ui_text
    J $CXX $FLAGS $ARCH -Iinclude tests/test_gltf.cpp $VKLIBS -o build/test_gltf
    # No renderer: fracture is arithmetic on triangles, so the test runs
    # anywhere, including a machine with no GPU and no display.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_fracture.cpp src/dai_fracture.cpp \
        src/dai_gltf_geom.cpp src/dai_gltf_write.cpp src/dai_json.cpp -o build/test_fracture
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_update.cpp src/dai_update.cpp src/dai_http.cpp \
        src/dai_json.cpp -o build/test_update
    J $CXX $FLAGS $ARCH -Iinclude tests/test_particles.cpp $VKLIBS -o build/test_particles
    J $CXX $FLAGS $ARCH -Iinclude tests/test_skinning.cpp $VKLIBS -o build/test_skinning
    J $CXX $FLAGS $ARCH -Iinclude tests/test_ui.cpp $VKLIBS -o build/test_ui
    # The world clipped into the scene window, and picking in the same pixels.
    J $CXX $FLAGS $ARCH -Iinclude tests/test_viewport.cpp $EVKLIBS -o build/test_viewport
    # Exit 77 = "no Vulkan device here" (headers present, no driver). That is a
    # skip, not a failure - CI runners without lavapipe hit exactly this.
    Jwait
    DAI_SHADER_DIR=shaders ./build/test_viewport || { rc=$?; [ "$rc" = 77 ] && echo "   (skipped: no Vulkan device)" || exit $rc; }
    # Windows and the solid texel every rectangle in the interface is drawn
    # with. Needs no renderer: it reads the atlas and the vertices.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_ui_window.cpp src/dai_ui.cpp $FONT_SRC \
        src/dai_svg.cpp src/dai_icons.cpp src/dai_tr.cpp -o build/test_ui_window
    # Text fields: selection, caret, Home/End, Escape - and the resize edges.
    # No renderer: input in, vertices out.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_ui_field.cpp src/dai_ui.cpp $FONT_SRC \
        src/dai_svg.cpp src/dai_icons.cpp src/dai_tr.cpp -o build/test_ui_field
Jwait
    ./build/test_ui_field
    # Docked panels tile and never overlap - the property the whole layout
    # rewrite exists for.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_dock.cpp src/dai_dock.cpp src/dai_ui.cpp \
        $FONT_SRC src/dai_svg.cpp src/dai_icons.cpp src/dai_tr.cpp -o build/test_dock
Jwait
    ./build/test_dock
    # A folder is a project: creation, validation, settings round trip.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_project.cpp src/dai_project.cpp \
        -o build/test_project
Jwait
    ./build/test_project
    J $CXX $FLAGS $ARCH -Iinclude tests/test_editor_ui.cpp $EVKLIBS -o build/test_editor_ui
    J $CXX $FLAGS $ARCH -Iinclude tests/test_material_inspector.cpp $EVKLIBS -o build/test_material_inspector
    # Which files the scene can place, and which it can paint with. No window,
    # no renderer - it links the editor UI for two functions and asks them.
    J $CXX $FLAGS $ARCH -Iinclude tests/test_assetkind.cpp $EVKLIBS -o build/test_assetkind
Jwait
    ./build/test_assetkind
    [ -n "${X11_LIB:-}" ] && J $CXX $FLAGS $ARCH -Iinclude tests/test_window.cpp $VKLIBS -o build/test_window
    # Two windows on one renderer: the claim that a torn off panel can be a
    # real OS window without a second render pass. Needs a display, so it is
    # built here and run by tools/run_tests.sh under Xvfb.
    [ -n "${X11_LIB:-}" ] && J $CXX $FLAGS $ARCH -Iinclude tests/test_window_two.cpp $VKLIBS -o build/test_window_two
    if [ -n "$ASSETS_LIB" ]; then
        J $CXX $FLAGS $ARCH -Iinclude -I"$MNEMOSYNE/include" tests/test_assets.cpp \
            $ASSETS_LIB $LIBS $VKLIBS -o build/test_assets
    fi
fi

Jwait
echo "-- diagnostics"
if [ "$VK_OK" = "1" ]; then
    J $CXX $FLAGS $ARCH -Iinclude tools/gizmo_shot.cpp $EVKLIBS -o build/gizmo_shot
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tools/gorge/gorge_shot.cpp tools/gorge/gorge_scene.cpp \
        tools/gorge/gorge_meshes.cpp src/land/{heightmap,scatter_rules}.cpp $VKLIBS -o build/gorge_shot
    # The hall: what the render effects do and cost, tools/hall/README.md.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tools/hall/*.cpp $VKLIBS -o build/hall_shot
    # The fracture baker needs no renderer: it reads geometry, cuts it and
    # writes geometry. Linking the Vulkan half in would make a build tool
    # depend on a GPU driver being present.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tools/daifracture.cpp src/dai_fracture.cpp src/dai_gltf_geom.cpp \
        src/dai_gltf_write.cpp src/dai_json.cpp -o build/daifracture
    J $CXX $FLAGS $ARCH -Iinclude tools/editor_shot.cpp $EVKLIBS -o build/editor_shot
    # The game-mode editor, photographed by the same tool and under the name
    # the review knows it by. The working shots go to build/editor_shots, the
    # one picture the drone show set is compared against goes next to it in
    # .gauntlet-shots - so nothing in that folder is a leftover nobody can
    # regenerate.
    Jwait
    mkdir -p build/editor_shots .gauntlet-shots
    DAI_SHADER_DIR=shaders ./build/editor_shot build/editor_shots 1600 900 .gauntlet-shots
    # The show panels, photographed. Next to editor_shot because it is the same
    # kind of tool, and RUN here rather than by hand: a screenshot somebody has
    # to remember to regenerate is a screenshot that is wrong by the second
    # review. It opens a real droneshow project, so the pictures also carry the
    # claim that the project type works. No display needed - the renderer draws
    # into an image and writes the PNG.
    J $CXX $FLAGS $ARCH -Iinclude tools/droneshow_shot.cpp $EVKLIBS -o build/droneshow_shot
    Jwait
    mkdir -p .gauntlet-shots
    # All three window sizes, from one command: the plain names are the
    # default 1600x900, `narrow-` is where a panel that guesses its layout
    # collides with itself, `wide-` is the projector in the control tent.
    # A set that only one person knows the incantation for is a set nobody
    # regenerates.
    DAI_SHADER_DIR=shaders ./build/droneshow_shot .gauntlet-shots 1600 900
    DAI_SHADER_DIR=shaders ./build/droneshow_shot .gauntlet-shots 1100 700  narrow-
    DAI_SHADER_DIR=shaders ./build/droneshow_shot .gauntlet-shots 1920 1080 wide-
fi

Jwait
echo "-- examples"
J $CXX $FLAGS $ARCH -Iinclude examples/hello_daidalos.cpp $LIBS -o build/hello_daidalos
if [ "$VK_OK" = "1" ]; then
    for ex in sandbox_demo vehicle_demo model_viewer window_demo particles_demo editor_demo; do
        [ -f "examples/$ex.cpp" ] || continue
        # The editor drives the asset layer directly (mount, list, instantiate),
        # so it links it in when it exists; the other examples stay lean.
        EXTRA=""
        EXTRA_I=""
        if [ "$ex" = "editor_demo" ] && [ -n "$ASSETS_LIB" ]; then
            EXTRA="$ASSETS_LIB"
            EXTRA_I="-I$MNEMOSYNE/include"
        fi
        [ "$ex" = "editor_demo" ] && EXTRA="build/libdaidalos_editor.a $EXTRA"
        # The editor runs the behaviours at play: link the script runtime in.
        if [ "$ex" = "editor_demo" ] && [ -n "$SCRIPT_LIB" ]; then
            EXTRA="$EXTRA $SCRIPT_LIB"
            EXTRA_I="$EXTRA_I -DDAI_WITH_SCRIPT"
        fi
        J $CXX $FLAGS $ARCH -Iinclude $EXTRA_I "examples/$ex.cpp" $EXTRA $VKLIBS -o "build/$ex"
    done
fi

Jwait
# The game session needs a script runtime: without QuickJS there is no game to
# ship and no agent tool, so neither is built.
if [ "$VK_OK" = "1" ] && [ -f "$QJS/libquickjs.a" ]; then
    echo "-- runtime"
    tools/build_runtime.sh linux 2>&1 | sed 's/^/   /'
Jwait
    echo "-- gate: the core carries no editor code"
    tools/check_core_headless.sh
elif [ "$VK_OK" = "1" ]; then
    echo "-- runtime, agent tool: skipped (extern/quickjs/libquickjs.a missing)"
fi
echo "-- ok"
Jwait
ls -la build/*.a build/test_daidalos build/hello_daidalos 2>/dev/null | sed 's/^/   /'

Jwait
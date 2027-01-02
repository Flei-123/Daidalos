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

. tools/flags.sh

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
# Which files belong to which part: tools/sources.txt. compile <group> [flags].
. "$(dirname "$0")/tools/sources.sh"
OBJ_DIR=build
FONT_SRC=$(sources font)      # linked into several tests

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
OBJS=""
compile sim $ENGINE_DEFS

Jwait
# Real backend: Talos through its C API. Optional the same way audio is
# - without it the engine still builds and DAI_PHYSICS_TALOS is refused rather
# than silently answered by another backend.
TALOS_LIB=""
if [ -f "$TALOS/TalC/talos.h" ] && [ -f "$TALOS/build/libtalos.a" ]; then
Jwait
    echo "-- physics backend: talos ($TALOS)"
    compile talos -I"$TALOS/TalC"
    TALOS_LIB="$TALOS/build/libtalos.a"
else
Jwait
    echo "-- physics backend: talos SKIPPED (no $TALOS/build/libtalos.a - run talos/build.sh)"
fi

Jwait
echo "-- audio"
compile audio $AUDIO_FLAGS

Jwait
echo "-- scene document and navigation"
compile document
compile material
compile nav -ffp-contract=off
CORE_OBJS=$OBJS

# The drone show pipeline is arithmetic on points and time: no renderer, no
# window, no physics backend. Its panels are in the group editor_ui.
Jwait
echo "-- editor (documents, docking, drone show)"
OBJS=""
compile editor
compile zip
EDITOR_OBJS=$OBJS
Jwait

# The texture baker goes into two archives, so its objects come first.
CXX="$CXX" FLAGS="$FLAGS" ARCH="$ARCH" bash tools/build_texture_objs.sh

# THREE layers. The core is what a game and an agent link; the editor is a
# separate archive on top that nothing below it may know about
# (tools/check_core_headless.sh). Removed first: `ar` keeps old members.
rm -f build/libdaidalos.a build/libdaidalos_vk.a build/libdaidalos_editor.a
ar rcs build/libdaidalos.a $CORE_OBJS
ar rcs build/libdaidalos_editor.a $EDITOR_OBJS

Jwait
tools/build_shaders.sh

VK_OK=0
if [ -f /usr/include/vulkan/vulkan.h ]; then
Jwait
    echo "-- renderer: vulkan 1.3"
    OBJS=""
    compile render
    # Window backend: DAI_WINDOW=x11|wayland|none (default: x11 if available).
    # Exactly one is linked - they define the same four entry points, which is
    # the same "one .cpp per platform" rule the renderer itself follows.
    X11_LIB=""
    DAI_WINDOW=${DAI_WINDOW:-auto}
    if [ "$DAI_WINDOW" = "auto" ]; then
        if [ -f /usr/include/X11/Xlib.h ]; then DAI_WINDOW=x11; else DAI_WINDOW=none; fi
    fi
    case "$DAI_WINDOW" in
    x11)
Jwait
        echo "-- window backend: X11"
        compile window_x11
        X11_LIB="-lX11"
        ;;
    wayland)
Jwait
        echo "-- window backend: Wayland"
        gcc $ARCH -O2 -Iinclude -Isrc -c src/generated/xdg-shell-protocol.c -o build/xdg-shell-protocol.o
        compile window_wayland
        OBJS="$OBJS build/xdg-shell-protocol.o"
        X11_LIB="-lwayland-client"
        ;;
    *)
Jwait
        echo "-- window backend: none (headless only)"
        ;;
    esac
    for group in media model_view particles font ui; do compile $group; done
    # Native (C++) behaviours carry their header as text.
    python3 tools/embed_native.py include/dai_native.h build/dai_native_header.cpp
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c build/dai_native_header.cpp -o build/dai_native_header.o
    # The shaders are also linked IN - the editor runs as one file anywhere,
    # and a shaders/ dir (or DAI_SHADER_DIR) still overrides when present.
Jwait
    python3 tools/embed_shaders.py shaders build/dai_shaders_embed.cpp
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -c build/dai_shaders_embed.cpp -o build/dai_shaders_embed.o
Jwait
    rm -f build/libdaidalos_vk.a
    ar rcs build/libdaidalos_vk.a $OBJS build/textures/*.o build/dai_shaders_embed.o build/dai_native_header.o
    OBJS=""
    compile editor_ui
    Jwait
    ar rs build/libdaidalos_editor.a $OBJS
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
    OBJS=""
    compile assets -I"$MNEMOSYNE/include"
Jwait
    ar rcs build/libdaidalos_assets.a $OBJS \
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
echo "-- every source file is in tools/sources.txt, and only there"
python3 tools/check_sources.py
python3 tools/check_ui_ways.py
python3 tools/check_test_env.py
python3 tools/check_kit_names.py
python3 tools/check_node_walks.py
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
    tools/make_vulkan_def.sh --check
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
echo "-- leak test: graphics memory is filled through vk_upload only"
# Cards map 256 MB of it at most; what does not fit lands in host memory unnoticed.
if grep -nE "HOST_MEMORY *\|.*DEVICE_LOCAL|vk_make_mapped_buffer\(.*DEVICE_LOCAL" src/rhi_vulkan*.cpp; then
    echo "   !! make it with vk_make_card_buffer (lines above)"; exit 1
fi
Jwait
echo "-- leak test: the host waits for the GPU only where the frames are counted"
# readback: a picture on its way out has a fence of its own, so that the next frame need not wait for it.
if grep -nE "vkQueueSubmit|vkWaitForFences" src/rhi_vulkan*.cpp | grep -vE "src/rhi_vulkan_(frames|present|image|readback)\.cpp"; then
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
    OBJS=""
    compile script -I"$QJS" -ffp-contract=off   # creatures act the same on every machine
    Jwait
    rm -f build/libdaidalos_script.a
    ar rcs build/libdaidalos_script.a $OBJS
    SCRIPT_LIB="build/libdaidalos_script.a $QJS/libquickjs.a"
else
Jwait
    echo "-- scripting: skipped (extern/quickjs not built)"
    SCRIPT_LIB=""
fi

Jwait
echo "-- tests"
J $CXX $FLAGS $ARCH -Iinclude tests/test_daidalos.cpp $LIBS -o build/test_daidalos
J $CXX $FLAGS $ARCH -Iinclude tests/test_surfaces.cpp $LIBS -o build/test_surfaces
J $CXX $FLAGS $ARCH -Iinclude tests/test_solids.cpp $LIBS -o build/test_solids
J $CXX $FLAGS $ARCH -Iinclude tests/test_vehicle.cpp $LIBS -o build/test_vehicle
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_image.cpp src/dai_inflate.cpp src/dai_png_read.cpp src/dai_jpeg.cpp -o build/test_image
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_deflate.cpp src/dai_image.cpp src/dai_deflate.cpp src/dai_inflate.cpp src/dai_png_read.cpp src/dai_jpeg.cpp -o build/test_deflate
J $CXX $FLAGS $ARCH -Iinclude tests/test_merge.cpp $LIBS -o build/test_merge
J $CXX $FLAGS $ARCH -Iinclude tests/test_save.cpp $LIBS -o build/test_save
J $CXX $FLAGS $ARCH -Iinclude tests/test_input.cpp $LIBS -o build/test_input
J $CXX $FLAGS $ARCH -Iinclude tests/test_nav.cpp $LIBS -o build/test_nav
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_range_store.cpp -o build/test_range_store
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_occlusion.cpp src/cull/occlusion.cpp src/cull/solid_box.cpp -o build/test_occlusion
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_light_merge.cpp src/light/light_merge.cpp -o build/test_light_merge
J $CXX $FLAGS $ARCH -Isrc/game tests/test_gamepad.cpp src/game/gamepad{,_xinput,_evdev}.cpp -o build/test_gamepad
J $CXX $FLAGS $ARCH -Iinclude -Isrc -Isrc/game tests/test_float.cpp src/game/float/float.cpp -o build/test_float
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_sound_path.cpp src/game/sound_path.cpp -o build/test_sound_path
J $CXX $FLAGS $ARCH -Iinclude -Isrc -Isrc/game/destruction tests/test_destruction.cpp src/game/destruction/{support,contact,coarse,tipping}.cpp -o build/test_destruction
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_rubble_meshes.cpp src/game/destruction/rubble_meshes.cpp src/game/shapes/mesh_data.cpp src/dai_fracture.cpp src/dai_gltf_geom.cpp src/dai_gltf_write.cpp src/dai_json.cpp -o build/test_rubble_meshes
J $CXX $FLAGS $ARCH -Isrc/game/wildfire tests/test_wildfire.cpp src/game/wildfire/spread.cpp -o build/test_wildfire
J $CXX $FLAGS $ARCH -Isrc/game/power tests/test_power.cpp src/game/power/power_grid.cpp -o build/test_power
J $CXX $FLAGS $ARCH -Isrc tests/test_net.cpp src/net/*.cpp -o build/test_net
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_figure.cpp src/figure/{rig,gait}.cpp -o build/test_figure
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_tentacle.cpp src/figure/{tentacle,tentacle_shapes,tentacle_solve,solids}.cpp -o build/test_tentacle
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_stride.cpp src/figure/{rig,stride,gait_measure,foot_lock}.cpp src/game/face/gaze_track.cpp -o build/test_stride
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_secondary.cpp src/figure/{rig,spring,inertial,lean}.cpp -o build/test_secondary

# The modelling core is its own archive and its test links nothing else: the
# moment it needs the renderer or the editor, this link fails.
Jwait
echo "-- modelling core"
CXX="$CXX" FLAGS="$FLAGS" ARCH="$ARCH" bash tools/build_model_lib.sh
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling.cpp build/libdaidalos_model.a -o build/test_modelling
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_forms.cpp build/libdaidalos_model.a -o build/test_modelling_forms
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_foliage.cpp build/libdaidalos_model.a -o build/test_modelling_foliage
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_growth.cpp build/libdaidalos_model.a -o build/test_modelling_growth
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_soft.cpp build/libdaidalos_model.a -o build/test_modelling_soft
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_weather.cpp build/libdaidalos_model.a -o build/test_modelling_weather
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_motion.cpp build/libdaidalos_model.a -o build/test_modelling_motion
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_modelling_text.cpp build/libdaidalos_model.a -o build/test_modelling_text
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_cad.cpp $(sources cad) build/libdaidalos_model.a -o build/test_cad
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_human.cpp build/libdaidalos_model.a -o build/test_human
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_clothes.cpp build/libdaidalos_model.a -o build/test_clothes
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_motion.cpp build/libdaidalos_model.a -o build/test_motion
J $CXX $FLAGS $ARCH -ffp-contract=off -Iinclude -Isrc tests/test_light_bake.cpp build/libdaidalos_model.a -o build/test_light_bake
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_daitex.cpp build/libdaidalos_model.a -o build/test_daitex
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_daitex_surfaces.cpp build/libdaidalos_model.a -o build/test_daitex_surfaces
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_daitex_marks.cpp build/libdaidalos_model.a -o build/test_daitex_marks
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
J $CXX $FLAGS $ARCH -Iinclude tests/test_doc_outline.cpp $LIBS -o build/test_doc_outline
J $CXX $FLAGS $ARCH -Iinclude tests/test_play.cpp $ELIBS -o build/test_play
J $CXX $FLAGS $ARCH -Iinclude tests/test_cam.cpp $ELIBS -o build/test_cam
if [ -n "${TALOS_LIB:-}" ]; then
    # The second real backend, held to the same claims as the first.
    J $CXX $FLAGS $ARCH -Iinclude tests/test_talos.cpp $LIBS -o build/test_talos
fi
if [ -n "$SCRIPT_LIB" ] && [ "$VK_OK" = "1" ]; then
    J $CXX $FLAGS $ARCH -Iinclude -Isrc -Iextern/quickjs tests/test_script.cpp $SCRIPT_LIB $VKLIBS -o build/test_script
    J $CXX $FLAGS $ARCH -Iinclude tests/test_kit_load.cpp $SCRIPT_LIB $VKLIBS -o build/test_kit_load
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
# -std=c++20 for Clay, src/uikit/layout_clay.cpp
J $CXX $FLAGS $ARCH -std=c++20 -Iinclude -Isrc tests/test_uikit.cpp src/uikit/*.cpp $FONT_SRC -o build/test_uikit
J $CXX $FLAGS $ARCH -std=c++20 -Iinclude -Isrc tests/test_loc.cpp src/loc/*.cpp src/dai_strings.cpp -o build/test_loc
# The SVG rasteriser: no renderer, no font, no window - it turns text into
# coverage, so the test reads the coverage back.
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_svg.cpp src/dai_svg.cpp src/dai_icons.cpp \
    -o build/test_svg
Jwait
./build/test_occlusion
./build/test_light_merge
./build/test_svg
# Thumbnails are arithmetic on triangles: no renderer, no window, and the
# checks read the pixels back. Run here rather than merely built.
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_thumb.cpp src/dai_thumb.cpp \
    -o build/test_thumb
# The film file: parser, curves and fades, without a renderer.
J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_land.cpp src/land/{heightmap,scatter_rules,sky_stops}.cpp \
    src/game/glow_plate.cpp src/dai_{image,deflate,inflate,png_read,jpeg}.cpp $LIBS -o build/test_land
J $CXX $FLAGS $ARCH -Iinclude -Isrc -Isrc/film tests/test_film.cpp \
    src/film/{words,time_value,parse,parse_tracks,parse_media,parse_video,curve,pixels,video_time,display_size,blink}.cpp \
    src/film/title/parse_title.cpp src/film/direction/{parse_direction,vocabulary,light_styles}.cpp -o build/test_film
J $CXX $FLAGS $ARCH -Iinclude -Isrc/game tests/test_between.cpp src/game/between/blend.cpp $LIBS -o build/test_between
# The film language: composition, solver and moves over hand made scenes.
J $CXX $FLAGS $ARCH -Iinclude -Isrc -Isrc/film -Isrc/game tests/test_film_direction.cpp \
    src/film/direction/{composition,solver,sight,motion,vocabulary,light_styles}.cpp src/film/shake.cpp -o build/test_film_direction
# Titles: layout, painting and what film.check says about them.
J $CXX $FLAGS $ARCH -Iinclude -Isrc -Isrc/film tests/test_titles.cpp \
    src/film/{words,time_value,parse,parse_tracks,parse_media,parse_video,curve,pixels,check_titles}.cpp \
    src/film/direction/{parse_direction,vocabulary,light_styles}.cpp \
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
    J $CXX $FLAGS $ARCH -Iinclude tests/test_bounce.cpp $VKLIBS -o build/test_bounce
    J $CXX $FLAGS $ARCH -Iinclude tests/test_effects.cpp $VKLIBS -o build/test_effects
    J $CXX $FLAGS $ARCH -Iinclude tests/test_baked_light.cpp $VKLIBS -o build/test_baked_light
    J $CXX $FLAGS $ARCH -Iinclude tests/test_reflection_probes.cpp $VKLIBS -o build/test_reflection_probes
    J $CXX $FLAGS $ARCH -Iinclude tests/test_rays.cpp $VKLIBS -o build/test_rays
    J $CXX $FLAGS $ARCH -Iinclude tests/test_area_lamps.cpp $VKLIBS -o build/test_area_lamps
    J $CXX $FLAGS $ARCH -Iinclude tests/test_glass.cpp $VKLIBS -o build/test_glass
    J $CXX $FLAGS $ARCH -Iinclude tests/test_glow.cpp $VKLIBS -o build/test_glow
    J $CXX $FLAGS $ARCH -Iinclude tests/test_smoke.cpp $VKLIBS -o build/test_smoke
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_first_picture.cpp $VKLIBS -o build/test_first_picture
    J $CXX $FLAGS $ARCH -Iinclude tests/test_point_shadow.cpp $VKLIBS -o build/test_point_shadow
    J $CXX $FLAGS $ARCH -Iinclude tests/test_charred.cpp $VKLIBS -o build/test_charred
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_slime.cpp src/game/slime/slime_{pipe,wall,sheet}.cpp src/game/shapes/mesh_data.cpp $VKLIBS -o build/test_slime
    J $CXX $FLAGS $ARCH -Iinclude tests/test_decals.cpp $VKLIBS -o build/test_decals
    J $CXX $FLAGS $ARCH -Iinclude tests/test_shadow_holes.cpp $VKLIBS -o build/test_shadow_holes
    J $CXX $FLAGS $ARCH -Iinclude tests/test_screens.cpp $VKLIBS -o build/test_screens
    J $CXX $FLAGS $ARCH -Iinclude tests/test_landscape.cpp $VKLIBS -o build/test_landscape
    J $CXX $FLAGS $ARCH -Iinclude tests/test_bloom.cpp $VKLIBS -o build/test_bloom
    J $CXX $FLAGS $ARCH -Iinclude tests/test_camera_guard.cpp $VKLIBS -o build/test_camera_guard
    J $CXX $FLAGS $ARCH -Iinclude tests/test_fog.cpp $VKLIBS -o build/test_fog
    J $CXX $FLAGS $ARCH -Iinclude tests/test_gather.cpp $VKLIBS -o build/test_gather
    J $CXX $FLAGS $ARCH -Iinclude tests/test_denoise.cpp $VKLIBS -o build/test_denoise
    J $CXX $FLAGS $ARCH -Iinclude tests/test_motion_blur.cpp $VKLIBS -o build/test_motion_blur
    J $CXX $FLAGS $ARCH -Iinclude tests/test_weather.cpp $VKLIBS -o build/test_weather
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_sky.cpp build/libdaidalos_model.a $VKLIBS -o build/test_sky
    J $CXX $FLAGS $ARCH -Iinclude tests/test_normal_map.cpp $VKLIBS -o build/test_normal_map
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_texture_memory.cpp $VKLIBS -o build/test_texture_memory
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_mesh_upload.cpp $VKLIBS -o build/test_mesh_upload
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_lamp_grid.cpp $VKLIBS -o build/test_lamp_grid
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_shadow_kept.cpp $VKLIBS -o build/test_shadow_kept
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_surface_detail.cpp $VKLIBS -o build/test_surface_detail
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_face.cpp src/face/*.cpp $VKLIBS -o build/test_face
    J $CXX $FLAGS $ARCH -Iinclude tests/test_terrain.cpp $VKLIBS -o build/test_terrain
    J $CXX $FLAGS $ARCH -Iinclude tests/test_water.cpp $VKLIBS -o build/test_water
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_sea.cpp src/sea/*.cpp -o build/test_sea
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_sea_picture.cpp src/sea/*.cpp $VKLIBS -o build/test_sea_picture
    J $CXX $FLAGS $ARCH -Iinclude tests/test_lod_fade.cpp $VKLIBS -o build/test_lod_fade
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_scatter.cpp src/land/{far_card,card_drawing}.cpp $VKLIBS -o build/test_scatter
    J $CXX $FLAGS $ARCH -Iinclude tests/test_upload_portions.cpp $VKLIBS -o build/test_upload_portions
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
J $CXX $FLAGS $ARCH -std=c++20 -Iinclude -Isrc tests/test_hud.cpp src/dai_ui.cpp $FONT_SRC src/uikit/*.cpp \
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
    # Against stand-ins for the driver, so it needs neither a display nor libvulkan.
    J $CXX $FLAGS $ARCH -Iinclude -Isrc tests/test_present_swapchain.cpp src/rhi_vulkan_present.cpp -o build/test_present_swapchain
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
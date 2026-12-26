# The headless suites, one after the other: several share fixed paths in /tmp.
own_display
TOTAL_PASS=0
TOTAL_FAIL=0
FAILED=""
MISSING=""
NOCOUNT=""

# Headless: arithmetic, documents, parsing, layout. No Vulkan instance is
# created, no window is opened.
SUITES="
test_daidalos
test_image
test_deflate
test_merge
test_save
test_input
test_nav
test_gamepad
test_editor
test_editor_live
test_doc
test_doc_outline
test_play
test_cam
test_talos
test_surfaces
test_vehicle
test_font
test_svg
test_keys
test_euler
test_modelling
test_modelling_forms
test_modelling_foliage
test_modelling_growth
test_modelling_soft
test_modelling_motion
test_modelling_text
test_light_bake
test_fracture
test_update
test_ui_window
test_ui_field
test_dock
test_project
test_droneshow
test_script
test_strings
test_hud
test_objmodel
test_spawn
test_assets
test_thumb
test_assetkind
test_editor_ui
test_material_inspector
test_window_two
test_daitex
test_daitex_surfaces
test_daitex_pictures
test_gputex
test_assetlib
test_assetlib_models
test_gltf_headless
test_ui_headless
test_viewport_headless
test_postfx
test_lod
test_hdr
test_effects
test_baked_light
test_reflection_probes
test_rays
test_area_lamps
test_glass
test_glow
test_smoke
test_shadow_holes
test_charred
test_point_shadow
test_screens
test_landscape
test_lod_fade
test_bloom
test_fog
test_weather
test_film
test_titles
test_sky
test_normal_map
test_texture_memory
test_mesh_upload
test_lamp_grid
test_shadow_kept
test_surface_detail
test_terrain
test_water
test_land
test_scatter
"
# The GPU-less HALVES of three suites that are on the GPU list as wholes.
#
# test_gltf, test_ui and test_viewport each open a Vulkan device - test_gltf in
# its second statement, test_ui in its last section, test_viewport in its first
# - so all three are excluded here, and with them everything they check that
# never wanted a device: the glTF container, the accessors, the writer and the
# round trip; the UI layer's batching, clicks, sliders and layout; the
# projection and picking arithmetic the whole editor's gizmo work stands on.
# Excluded tests rot - that sentence is written twice more in this file, and
# these three are the largest thing it was still true of.
#
# So the halves live in tests/test_*_headless.cpp (and tests/ui_cases.hpp, which
# test_ui itself now runs as well - the cases were MOVED, not copied), and they
# are compiled here because build.sh
# names its translation units one by one. Same flags, the archives
# that script produced, and a compile error turns the run red like a failing
# check would.
SPLIT_SUITES="test_gltf_headless test_ui_headless test_viewport_headless"

# test_postfx is in the list above rather than on the GPU line below, and the
# distinction is real: the suites on that line want a SWAPCHAIN, a display or a
# font atlas. test_postfx wants a DEVICE, and a software device is a device -
# it creates one, renders offscreen and reads the pixels back, which is what
# every check in it is made of. It skips itself with a printed reason and a
# 0/0 summary if no device can be created at all, so a machine without one
# reports the truth instead of a failure. Excluded tests rot, and this one
# guards the claim that post processing OFF leaves every reference image in
# this repository bit identical.
#
# test_image needs fixtures produced by a REAL encoder (Python zlib + PIL) -
# checking our decoder against our own encoder would prove nothing. Without
# them the suite reported eight failures that were not decoder bugs at all,
# just a missing directory. Generate them here, and if Python cannot, say so
# and skip the suite instead of painting the run red for the wrong reason.
PNGFIX=${PNGFIX:-/tmp/pngfix}
SUITES_SKIPPED=""
if [ ! -f "$PNGFIX/gradient.png" ]; then
    if python3 tools/make_png_fixtures.py "$PNGFIX" >/dev/null 2>&1; then
        echo "-- png fixtures generated in $PNGFIX"
    else
        echo "-- png fixtures NOT generated (needs python3 + numpy + Pillow) - skipping test_image"
        SUITES=$(printf '%s\n' "$SUITES" | grep -v '^test_image$')
        SUITES_SKIPPED="test_image"
    fi
fi


TALOS=${TALOS:-$PWD/../talos}
AULOS=${AULOS:-$PWD/../aulos}
SPLIT_LIBS=""
[ -f "$AULOS/build/libaulos.a" ] && SPLIT_LIBS="$SPLIT_LIBS $AULOS/build/libaulos.a"
[ -f "$TALOS/build/libtalos.a" ] && SPLIT_LIBS="$SPLIT_LIBS $TALOS/build/libtalos.a"
SPLIT_X11=""
[ -f /usr/include/X11/Xlib.h ] && SPLIT_X11="-lX11"
for s in $SPLIT_SUITES; do
    [ -f "tests/$s.cpp" ] || continue
    if [ ! -f build/libdaidalos.a ] || [ ! -f build/libdaidalos_vk.a ]; then
        echo "-- $s NOT compiled: build/libdaidalos*.a missing - run ./build.sh first"
        MISSING="$MISSING $s"
        continue
    fi
    # shellcheck disable=SC2086
    if g++ -std=c++17 -O2 -fno-rtti -ffp-contract=fast -pthread -Wall -Wno-unused-parameter \
           -Iinclude -Itests "tests/$s.cpp" \
           build/libdaidalos_editor.a \
           build/libdaidalos_vk.a build/libdaidalos.a build/libdaidalos_vk.a $SPLIT_LIBS \
           -lvulkan $SPLIT_X11 -lpthread -lm -ldl -o "build/$s" \
           >"build/$s.build.log" 2>&1; then
        echo "-- $s compiled (the GPU-less half of a suite build.sh does not name)"
    else
        echo "-- $s did NOT compile:"
        head -12 "build/$s.build.log" | sed 's/^/    /'
        FAILED="$FAILED $s"
        rm -f "build/$s"
    fi
done

for s in $SUITES; do
    BIN="build/$s"
    if [ ! -x "$BIN" ]; then
        MISSING="$MISSING $s"
        continue
    fi
    ARGS=""
    [ "$s" = "test_image" ] && ARGS="$PNGFIX"
    # 120 s is the cap for a suite that is arithmetic on a document. One suite
    # is not: test_droneshow's last plan case flies 10000 drones through the
    # separation solver, which is the O(n^2) pass the whole show mode rests on,
    # and it needs 181 s of -O3 on this machine (measured; the 10000 row of its
    # own scaling table reports 20.9 s of that for one layer alone). It was
    # being killed at 120 s and reported "0/0 rc=124 FAIL", which cost the run
    # its 491 green checks and painted it RED over a suite that passes.
    #
    # The cap is raised for that ONE suite, by name, and not for the rest: a
    # blanket 600 s would turn a real hang anywhere else into a ten minute
    # wait. build.sh runs the same binary to completion at its line 363, so the
    # number below is the runtime that script already pays.
    TMO=120
    [ "$s" = "test_droneshow" ] && TMO=600
    if [ "$s" = "test_window_two" ]; then
        OUT=$(DAI_SHADER_DIR=shaders DISPLAY="$DAI_TEST_DISPLAY" timed "$s" timeout "$TMO" "$BIN" 2>&1)
    else
        OUT=$(DAI_SHADER_DIR=shaders timed "$s" timeout "$TMO" "$BIN" $ARGS 2>&1)
    fi
    RC=$?
    # The suites do NOT all print the same summary. Four shapes exist:
    #
    #   "51 passed, 0 failed"            most of the newer C++ suites
    #   "51 bestanden, 0 fehlgeschlagen" the ones written in German
    #   "ok: 184 checks, 0 failures"     the project/fracture/update suites
    #   "ok: 32 key codes match ..."     test_keys, which counts nothing
    #
    # Reading only the first shape is how eight suites - among them
    # test_daidalos with its 51 cases - were reported as "0/0  ok" for months.
    # Zero passed and zero failed is not a pass, it is a suite nobody read.
    P=$(printf '%s\n' "$OUT" | grep -oE '[0-9]+ (passed|bestanden|checks)' | tail -1 | grep -oE '[0-9]+')
    F=$(printf '%s\n' "$OUT" | grep -oE '[0-9]+ (failed|fehlgeschlagen|failures|wrong)' | tail -1 | grep -oE '[0-9]+')
    [ -z "${P:-}" ] && P=0
    [ -z "${F:-}" ] && F=0
    # A suite that ran, exited 0 and reported no counts at all is a suite whose
    # summary line changed shape - flag it instead of scoring it as fine.
    if [ "$P" = "0" ] && [ "$F" = "0" ] && [ "$RC" = "0" ]; then
        NOCOUNT="$NOCOUNT $s"
    fi
    TOTAL_PASS=$((TOTAL_PASS + P))
    TOTAL_FAIL=$((TOTAL_FAIL + F))
    if [ "$RC" != "0" ] || [ "$F" != "0" ]; then
        FAILED="$FAILED $s"
        printf '%-20s %3s/%-3s  rc=%s  FAIL\n' "$s" "$P" "$F" "$RC"
        printf '%s\n' "$OUT" | grep -iE 'fail|assert|error' | head -12 | sed 's/^/    /'
    else
        printf '%-20s %3s/%-3s  ok\n' "$s" "$P" "$F"
        [ "$VERBOSE" = "1" ] && printf '%s\n' "$OUT" | sed 's/^/    /'
    fi
done

tally "$TOTAL_PASS" "$TOTAL_FAIL"
for s in $FAILED; do red "$s"; done
for s in $MISSING; do absent "$s"; done
for s in $NOCOUNT; do report "nocount $s"; done
for s in $SUITES_SKIPPED; do report "skipped $s"; done

# The gate of the lanes themselves: a red or dead lane must turn the run red.
if have_python; then
    STRICT=1 passed_suite test_testrun timeout 120 python3 tests/test_testrun.py
fi

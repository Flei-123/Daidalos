# The knobs of a test run, in one place. The server is shared, hence the cap.
LANE_DEFAULT=6
LANE_MOST=8
# A software renderer takes every core it sees; side by side each lane gets a share.
export LP_NUM_THREADS=${LP_NUM_THREADS:-8}
# Longest lanes first, so that they start at once. The oddjobs bake is pure simulation.
LANES="oddjobs_shots agent agent_more agent_rest park units editor ray_units oddjobs_check"

lane_count() {
    local n=${DAI_TEST_LANES:-$LANE_DEFAULT}
    case "$n" in ''|*[!0-9]*|0) n=$LANE_DEFAULT ;; esac
    if [ "$n" -gt "$LANE_MOST" ]; then n=$LANE_MOST; fi
    echo "$n"
}

# Deliberately NOT here (each needs a GPU or a display). The list is a VARIABLE
# rather than a comment because the run prints it: a suite that is quietly
# absent looks exactly like a suite that passed, and "all green" over an
# unnamed exclusion is the sentence this script exists to stop.
GPU_ONLY="test_render_visual test_ui_text test_gltf test_particles test_skinning test_ui test_viewport test_window"
#
# test_editor_ui was on that list too and did not belong there either: it
# creates no renderer and opens no window, it feeds the panels a pointer and
# reads the vertices back. Excluded, it rotted - the hierarchy grew a search
# box above its tree and nine checks had been clicking one row too high for
# months. It runs here now, and it carries the check that the gizmo lands on
# the object it moves.
#
# test_assets USED to be on that list and does not belong there: it mounts a
# folder and reads geometry, and the only thing it ever wanted a renderer for
# is a handle it never draws. It was excluded, so nobody noticed it had gone
# red - [8c] was still asserting that a .png is junk months after the browser
# started opening textures on purpose. Excluded tests rot.

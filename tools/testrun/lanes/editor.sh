# Everything that needs the editor, a screen or build/modeling_shot, one after the
# other: the bridge tools use overlapping ports (8391, 8393) and fixed paths in /tmp
# and projects/Untitled, and each step needs what an earlier one compiled.
own_display
mkdir -p "$SHOTS"
on_screen() { DAI_SHADER_DIR=shaders DISPLAY="$DAI_TEST_DISPLAY" "$@"; }

# The drone show panels, photographed. Not a suite - it asserts nothing - but
# the pictures are half of what the show mode is judged on, and a picture that
# somebody has to remember to regenerate is a picture that is wrong by the next
# review. It needs a renderer, so it runs on the virtual screen the two-window
# test already brought up, and a non-zero exit turns the run red like any suite.
if [ -x build/droneshow_shot ]; then
    # All three sets, exactly as build.sh makes them: the plain names at
    # 1600x900, `narrow-` at 1100x700 where a panel that guesses its layout
    # collides with itself, `wide-` at 1920x1080. One size refreshed and two
    # left from last month is worse than none, because the stale two look
    # current.
    for SET in 1600x900: 1100x700:narrow- 1920x1080:wide-; do
        DIM=${SET%%:*}; TAG=${SET#*:}
        SW=${DIM%%x*}; SH=${DIM##*x}
        picture "droneshow_shot ${TAG:-plain}" "droneshow_shot(${SW}x${SH})" "$SHOTS ${SW}x${SH}" \
                on_screen timeout 300 ./build/droneshow_shot "$SHOTS" "$SW" "$SH" "$TAG"
    done
else
    absent droneshow_shot
fi

# The game-mode picture that sits beside the show sets, from the tool that
# makes the editor's own shots. Same reason: a picture nobody can regenerate is
# a picture that is wrong by the next review.
if [ -x build/editor_shot ]; then
    mkdir -p build/editor_shots
    picture editor_shot editor_shot "$SHOTS/09-game-mode-editor.png" \
            on_screen timeout 300 ./build/editor_shot build/editor_shots 1600 900 "$SHOTS"
else
    absent editor_shot
fi

# The Jarvis bridge, end to end against the editor that build.sh just made.
# A suite like any other - it prints "ok: N checks, 0 failures" and its checks
# are counted in the total - except that it is written in Python, because what
# it is testing is a SOCKET, and a test that links the thing it talks to can
# only prove the function call. It starts build/editor_demo twice (once
# without DAI_BRIDGE_PORT, to prove the socket stays shut) so it needs the
# virtual screen the two-window test already brought up.
if [ -x build/editor_demo ] && have_python; then
    checks_suite bridge_check on_screen timeout 300 python3 tools/bridge_check.py
else
    absent bridge_check
fi

. "$TESTRUN/lanes/editor/modeling.sh"
. "$TESTRUN/lanes/editor/rooms.sh"
. "$TESTRUN/lanes/editor/blockout.sh"

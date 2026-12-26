# Whether what was tested and what is quoted still belong to this checkout.
# The SHIPPED binary, and whether it is still this checkout.
#
# innen_walk, innen_haus and the door test all measure build/daidalos_runtime -
# the exported game - on purpose: an editor that behaves and a game that does
# not is the bug those tests exist to catch. But ./build.sh does not build the
# runtime (tools/build_runtime.sh does), so the day somebody changes a host
# binding and runs only ./build.sh, those tests keep passing against
# YESTERDAY'S game and report numbers about code that no longer exists. That
# happened here with scene.spawn: the rule worked, the test said "the house
# never started", and the reason was a binary an hour old. Older than a source
# file it was built from is now RED, not a surprise at three in the morning.
RT_BIN=build/daidalos_runtime
if [ -f "$RT_BIN" ]; then
    RT_NEWER=$(find include src examples -type f \( -name '*.h' -o -name '*.inl' -o -name '*.cpp' -o -name '*.hpp' \) -newer "$RT_BIN" -print 2>/dev/null | head -3)
    if [ -n "$RT_NEWER" ]; then
        FAILED="$FAILED runtime(stale)"
        echo "-- $RT_BIN is older than sources it was built from:"
        echo "$RT_NEWER" | sed 's/^/     /'
        echo "   re-run tools/build_runtime.sh linux - the game tests measure this binary"
    fi
fi

WIN_LOG=build/last_win.log
WIN_EXE=build-win/editor_demo.exe
# ...and before any of it is quoted, whether the receipt is still true.
#
# A log is a claim about a binary that was built from sources. Two ways that
# claim goes stale, and both of them happened here: the log was written by
# hand from a piped run and then the exe was rebuilt without it (log older
# than the exe), or the exe is genuinely from this log but somebody has edited
# the engine since (log older than a source file). Either way RUN.md would go
# out quoting "ok: build-win/editor_demo.exe" about a build that no longer
# describes the checkout. Both turn the run RED rather than being explained in
# a paragraph nobody reads. ./build_win.sh writes the log itself now, so the
# fix for both is the same one command.
if [ -f "$WIN_EXE" ]; then
    if [ ! -f "$WIN_LOG" ]; then
        FAILED="$FAILED win-log(missing)"
        echo "-- $WIN_EXE exists but $WIN_LOG does not - run ./build_win.sh"
    elif [ "$WIN_EXE" -nt "$WIN_LOG" ]; then
        FAILED="$FAILED win-log(older-than-exe)"
        echo "-- $WIN_LOG is older than $WIN_EXE - the log is not this build's receipt"
    fi
fi
if [ -f "$WIN_LOG" ]; then
    WIN_NEWER=$(find include src -type f -newer "$WIN_LOG" -print 2>/dev/null | head -3)
    if [ -n "$WIN_NEWER" ]; then
        FAILED="$FAILED win-log(stale)"
        echo "-- $WIN_LOG is older than sources it claims to have built:"
        echo "$WIN_NEWER" | sed 's/^/     /'
        echo "   re-run ./build_win.sh"
    fi
fi

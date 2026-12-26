#!/bin/bash
# Runs every test binary that can run WITHOUT a GPU or a display, and prints
# one total at the end.
#
# Why this script exists: build.sh compiles ~35 test binaries and only ever
# RAN seven of them. tests/test_doc.cpp went red in commit 96b3db2 (the prefab
# root stopped being an empty wrapper, the test still counted the wrapper) and
# nobody noticed for two releases, because nothing ever executed it. A test
# that is only compiled is a syntax check with extra steps.
#
#   tools/run_tests.sh          # the headless set
#   tools/run_tests.sh -v       # show the output of every suite, not just fails
#
# The suites run in lanes side by side (tools/testrun/README.md);
# DAI_TEST_LANES=1 runs them one after the other.
#
# Anything needing a swapchain, an X11 display or a real font atlas is NOT in
# this list - those stay manual, and the reason is written next to each one.
set -u
cd "$(dirname "$0")/.."

export VERBOSE=0
[ "${1:-}" = "-v" ] && VERBOSE=1

# Everything this run prints also lands in build/last_run.log, APPENDED after
# whatever ./build.sh left there. RUN.md quotes two numbers - the drone show
# suite's check count out of the build, and the TOTAL out of this script - and
# a document that quotes a number nobody can re-read is a document that ages
# into fiction. The file is the receipt for both, in the order the two commands
# are documented in.
#
# Done by re-running the script through `tee` once rather than by redirecting
# with a process substitution: the exit code has to survive (a red run must stay
# red), and a background `tee` can lose the last lines when the shell exits
# under it - which would drop exactly the TOTAL line this exists for.
if [ "${DAI_RUN_LOG:-}" != "1" ]; then
    mkdir -p build
    echo "=== tools/run_tests.sh $(date -u '+%Y-%m-%dT%H:%M:%SZ') ===" >> build/last_run.log
    DAI_RUN_LOG=1 "$0" "$@" 2>&1 | tee -a build/last_run.log
    exit "${PIPESTATUS[0]}"
fi

export TESTRUN="$PWD/tools/testrun"
. "$TESTRUN/config.sh"
. "$TESTRUN/lanes.sh"

# The shared no-German guard of Firn (frozen counts in no-german.baseline.json); it needs no build.
GUARD_FAIL=0
GATE_FAIL=0
if ! bash "${FIRN:-/root/firn}/tools/english/no_german_ci.sh" .; then GUARD_FAIL=1; fi
# The core and the agent tool carry no editor code; needs the archives of build.sh.
if ! bash tools/check_core_headless.sh; then GATE_FAIL=1; fi

export DAI_SHOTS_DIR=${DAI_SHOTS_DIR:-.gauntlet-shots}
SHOTS=$DAI_SHOTS_DIR
# The mark this run photographs against. Without it the guard below judges
# whatever has accumulated in the directory: .gauntlet-shots still held five
# editor shots from 09.09. that no script in this tree produces any more, and
# two of them were the same picture - which is a true statement about a dead
# run and a permanently red suite for a reason that is history, not code.
SHOT_MARK=$(mktemp "${TMPDIR:-/tmp}/dai-shotmark.XXXXXX")
mkdir -p "$SHOTS" build

# Several lanes play the shipped runtime, so it is built before they start.
# build.sh does not build it (it links what build.sh made).
[ -x build/daidalos_runtime ] || ./tools/build_runtime.sh linux >/dev/null 2>&1

RESULTS=$(mktemp -d "${TMPDIR:-/tmp}/dai-lanes.XXXXXX")
started=$SECONDS
count=$(lane_count)
echo "-- $count lanes side by side: $LANES"
run_lanes "$TESTRUN/lanes" "$RESULTS" "$count" $LANES
# parallel.sh has set its own EXIT trap; this one replaces it and does both.
trap 'rm -rf "$RESULTS" "$SHOT_MARK"; _j_cleanup' EXIT

. "$TESTRUN/checks.sh"
. "$TESTRUN/receipts.sh"
. "$TESTRUN/summary.sh"

echo "-------------------------------------------"
echo "-- seconds and server load per suite and lane ($((SECONDS - started)) s for all lanes):"
printf '%s' "$TIMES" | sed 's/^/     /'
printf 'TOTAL %d passed, %d failed\n' "$TOTAL_PASS" "$TOTAL_FAIL"
echo "not run (needs GPU): $GPU_ONLY"
[ -n "$MISSING" ] && echo "not built:$MISSING"
[ -n "$SUITES_SKIPPED" ] && echo "skipped:$SUITES_SKIPPED"
[ -n "$NOCOUNT" ] && echo "no counts parsed (summary line changed shape?):$NOCOUNT"
if [ -n "$FAILED" ]; then
    echo "RED:$FAILED"
    exit 1
fi
echo "all green"

#!/bin/bash
# run_lane.sh <lane.sh> <result file>. Always exits 0: a red suite is a result,
# and a lane that died is told apart by its missing "done" line.
set -u
. "$(dirname "$0")/lib.sh"
LANE_RESULT=$2
VERBOSE=${VERBOSE:-0}
SHOTS=${DAI_SHOTS_DIR:-.gauntlet-shots}
: > "$LANE_RESULT"
name=$(basename "$1" .sh)
(
    started=$SECONDS
    . "$1"
    report "time lane:$name $((SECONDS - started))s load $(cut -d' ' -f1 /proc/loadavg)"
    report "done"
)
exit 0

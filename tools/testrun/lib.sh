# What a lane reports and how one suite is run. A lane is its own process: it
# writes "kind value" lines to $LANE_RESULT, and the run adds them up afterwards.

report() { printf '%s\n' "$*" >> "$LANE_RESULT"; }
tally() { report "pass $1"; report "fail $2"; }
red() { report "red $1"; }
absent() { report "missing $1"; }
have_python() { command -v python3 >/dev/null 2>&1; }

last_number() { printf '%s\n' "$1" | grep -oE "[0-9]+ ($2)" | tail -1 | grep -oE '^[0-9]+'; }

suite_line() { printf '%-20s %3s/%-3s  %s\n' "$@"; }
show_all() { [ "$VERBOSE" = "1" ] && printf '%s\n' "$1" | sed 's/^/    /'; return 0; }
show_tail() { printf '%s\n' "$2" | tail -"$1" | sed 's/^/    /'; }

# Seconds and load per suite, so that the next round knows where the time goes.
timed() {
    local name=$1 start=$SECONDS
    shift
    "$@"
    local rc=$?
    report "time $name $((SECONDS - start))s load $(cut -d' ' -f1 /proc/loadavg)"
    return $rc
}

# A suite that ends in "N checks, M failures"; the checks include the failures.
checks_suite() {
    local name=$1 out rc p f
    shift
    out=$(timed "$name" "$@" 2>&1); rc=$?
    p=$(last_number "$out" checks); f=$(last_number "$out" failures)
    p=${p:-0}; f=${f:-0}
    tally $((p - f)) "$f"
    if [ "$rc" = "0" ] && [ "$f" = "0" ] && [ "$p" != "0" ]; then
        suite_line "$name" "$p" "$f" "${SUITE_NOTE:-ok}"; show_all "$out"
    else
        red "$name"; suite_line "$name" "$p" "$f" "rc=$rc  FAIL"; show_tail 12 "$out"
    fi
}

# A suite that ends in "N passed, M failed". STRICT=1: any failure counts, not only the exit code.
passed_suite() {
    local name=$1 out rc p f
    shift
    out=$(timed "$name" "$@" 2>&1); rc=$?
    p=$(last_number "$out" passed); f=$(last_number "$out" failed)
    p=${p:-0}; f=${f:-0}
    tally "$p" "$f"
    if [ "$rc" = "0" ] && [ "$p" != "0" ] && { [ "${STRICT:-0}" = "0" ] || [ "$f" = "0" ]; }; then
        suite_line "$name" "$p" "$f" ok; show_all "$out"
    else
        red "$name"; suite_line "$name" "$p" "$f" "rc=$rc  FAIL"; show_tail 12 "$out"
    fi
}

# A tool that only takes pictures: red on its exit code, nothing to count.
# picture <line name> <name when red> <what it wrote> <command...>
picture() {
    local name=$1 failed_as=$2 wrote=$3 out rc
    shift 3
    out=$(timed "$name" "$@" 2>&1); rc=$?
    if [ "$rc" = "0" ]; then
        suite_line "$name" - - "ok  ($wrote)"; show_all "$out"
    else
        red "$failed_as"; suite_line "$name" - - "rc=$rc  FAIL"; show_tail 10 "$out"
    fi
}

# A virtual screen of the lane's own: two lanes on one screen would see each other's windows.
own_display() {
    if [ -n "${DAI_TEST_DISPLAY:-}" ]; then return 0; fi
    if ! command -v Xvfb >/dev/null 2>&1; then
        echo "-- no Xvfb: window tests will report themselves skipped"
        DAI_TEST_DISPLAY=:77
        return 0
    fi
    local number="$LANE_RESULT.display"
    Xvfb -displayfd 3 -screen 0 1024x640x24 3>"$number" >/dev/null 2>&1 &
    XVFB_PID=$!
    trap 'kill $XVFB_PID 2>/dev/null' EXIT
    local i
    for i in $(seq 1 100); do [ -s "$number" ] && break; sleep 0.1; done
    DAI_TEST_DISPLAY=":$(cat "$number")"
}

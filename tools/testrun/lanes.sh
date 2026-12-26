# Runs lanes side by side (J/Jwait of tools/parallel.sh: the output of one lane
# comes out in one piece) and adds up what they reported.
TOTAL_PASS=0
TOTAL_FAIL=0
FAILED=""
MISSING=""
NOCOUNT=""
SUITES_SKIPPED=""
TIMES=""

# run_lanes <lane dir> <result dir> <count> <lane...>
run_lanes() {
    local dir=$1 results=$2 lane
    DAI_JOBS=$3
    shift 3
    . "$TESTRUN/../parallel.sh"
    for lane in "$@"; do
        J bash "$TESTRUN/run_lane.sh" "$dir/$lane.sh" "$results/$lane"
    done
    Jwait
    for lane in "$@"; do merge_lane "$lane" "$results/$lane"; done
}

merge_lane() {
    local lane=$1 file=$2 kind value finished=0
    if [ -f "$file" ]; then
        while read -r kind value; do
            case "$kind" in
                pass) TOTAL_PASS=$((TOTAL_PASS + value)) ;;
                fail) TOTAL_FAIL=$((TOTAL_FAIL + value)) ;;
                red) FAILED="$FAILED $value" ;;
                missing) MISSING="$MISSING $value" ;;
                nocount) NOCOUNT="$NOCOUNT $value" ;;
                skipped) SUITES_SKIPPED="$SUITES_SKIPPED $value" ;;
                time) TIMES="$TIMES$value"$'\n' ;;
                done) finished=1 ;;
            esac
        done < "$file"
    fi
    if [ "$finished" = "0" ]; then FAILED="$FAILED lane:$lane(died)"; fi
}

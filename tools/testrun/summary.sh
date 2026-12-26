# RUN.md and the lines at the end of a run.
if [ "$GUARD_FAIL" -ne 0 ]; then FAILED="$FAILED no_german_guard"; fi
if [ "$GATE_FAIL" -ne 0 ]; then FAILED="$FAILED core_headless_gate"; fi
if [ -f RUN.md ]; then
    if [ -f "$WIN_LOG" ]; then
        # The tail worth quoting: the section headers and the "ok:" lines the
        # script prints, up to and including the editor. Compiler warnings in
        # between are not what the document is claiming.
        # The log's own timestamp goes into the block with the lines: a quoted
        # "ok:" with no date on it cannot be told from one a year old, and the
        # staleness check above is a line in a terminal nobody keeps.
        WIN_STAMP=$(date -u -r "$WIN_LOG" '+%Y-%m-%dT%H:%M:%SZ' 2>/dev/null || echo unknown)
        WIN_TAIL=$(printf '%s\n%s' \
                   "$(grep -E '^(-- |   ok: )' "$WIN_LOG" | tail -5)" \
                   "(build/last_win.log written $WIN_STAMP by ./build_win.sh)")
        case "$WIN_TAIL" in
            *"ok: build-win/editor_demo.exe"*)
                if grep -q 'BEGIN win tail' RUN.md; then
                    awk -v tail="$WIN_TAIL" '
                        /BEGIN win tail/ { print; print "```"; print tail; print "```"; skip = 1; next }
                        /END win tail/   { skip = 0 }
                        !skip            { print }
                    ' RUN.md > build/RUN.md.win && mv build/RUN.md.win RUN.md
                    echo "-- RUN.md: the Windows tail block refreshed from $WIN_LOG"
                else
                    echo "-- RUN.md has no 'BEGIN win tail' marker - nothing refreshed"
                fi
                ;;
            *)
                echo "-- $WIN_LOG does not end in 'ok: build-win/editor_demo.exe' - RUN.md left alone"
                ;;
        esac
    else
        echo "-- no $WIN_LOG (run ./build_win.sh) - RUN.md's Windows tail is whatever it was"
    fi
    # Only INSIDE the generated block. The paragraph under it explains what
    # went wrong last round and has to be able to say the word out loud - a
    # guard that cannot tell a quoted mistake from the mistake itself turns
    # every honest post mortem red.
    if awk '/BEGIN win tail/ { inb = 1; next } /END win tail/ { inb = 0 } inb' RUN.md |
       grep -q 'WIN_TAIL_PLACEHOLDER'; then
        FAILED="$FAILED RUN.md(win-tail-placeholder)"
        echo "-- RUN.md's Windows tail block still contains WIN_TAIL_PLACEHOLDER"
    fi
    # And the number this script just made, next to the one the document
    # quotes. Said out loud rather than enforced: RUN.md is written after the
    # run it documents, so a run that is still going cannot be wrong about it -
    # but a difference nobody prints is a difference nobody notices.
    RUN_MD_TOTAL=$(grep -oE '^TOTAL [0-9]+ passed' RUN.md | tail -1 | grep -oE '[0-9]+')
    if [ -n "${RUN_MD_TOTAL:-}" ] && [ "$RUN_MD_TOTAL" != "$TOTAL_PASS" ]; then
        echo "-- RUN.md quotes TOTAL $RUN_MD_TOTAL passed, this run made $TOTAL_PASS"
    fi
    # ...and then it stops quoting and starts REPORTING. The Windows tail above
    # is generated for a reason that applies to the total word for word: a
    # number typed into a document by hand is a number that is one round out of
    # date by the next review, and this one was - the file said 2219 while the
    # suites made thousands more. Same two marker mechanism, same three lines
    # the script prints at the bottom of this run.
    if grep -q 'BEGIN totals' RUN.md; then
        TOTALS_BLOCK=$(printf 'TOTAL %d passed, %d failed\nnot run (needs GPU): %s\n%s' \
                       "$TOTAL_PASS" "$TOTAL_FAIL" "$GPU_ONLY" \
                       "$([ -n "$FAILED" ] && echo "RED:$FAILED" || echo "all green")")
        awk -v tot="$TOTALS_BLOCK" '
            /BEGIN totals/ { print; print "```"; print tot; print "```"; skip = 1; next }
            /END totals/   { skip = 0 }
            !skip          { print }
        ' RUN.md > build/RUN.md.tot && mv build/RUN.md.tot RUN.md
        echo "-- RUN.md: the totals block refreshed from this run"
    else
        echo "-- RUN.md has no 'BEGIN totals' marker - the total in it is whatever was typed"
    fi
fi

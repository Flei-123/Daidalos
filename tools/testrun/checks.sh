# Judged once every lane is done: the pictures of this run.
# Every picture in the shots directory, hashed against every other one.
#
# Four of them - 04-storyboard, 05-parameters, 06-validation, 07-preview-full -
# went out byte identical in all three sizes: the three panels those names
# promise had moved into the editor's own dock and the shot tool was still
# calling a function that registers nothing, so it photographed the preview
# four times. Nothing noticed, because nothing looked. Two files with the same
# content are one picture with two captions, and a captioned duplicate is worse
# than a missing file: it reads as evidence. One md5 per file, and any pair
# that matches turns the run red with both names printed.
if [ -d "$SHOTS" ]; then
    DUPES=$(md5sum "$SHOTS"/*.png 2>/dev/null | sort | awk '
        { if ($1 == last_h) { if (!shown[$1]++) printf "   %s\n", last_f; printf "   %s\n", $2; n++ }
          last_h = $1; last_f = $2 }
        END { exit (n > 0 ? 1 : 0) }')
    if [ -n "$DUPES" ]; then
        FAILED="$FAILED shots(duplicate-pictures)"
        echo "-- two shots in $SHOTS are the SAME picture under different names:"
        printf '%s\n' "$DUPES"
    else
        SHOT_N=$(ls "$SHOTS"/*.png 2>/dev/null | wc -l)
        echo "-- $SHOT_N shots in $SHOTS, no two of them the same picture"
    fi
fi


# ---- and the text in them has to fit its box ------------------------------
# M3: tools/modeling_shot.cpp writes <shot>.layout.json next to every picture -
# every string with the box it went into and the clip it sat under. CUT_OFF and
# OVERLAP are always errors (nobody decides those); a label the panel shortened
# itself is a note, because a 174 px tree showing "Wall.Front.D..." is behaving
# and an inspector reading "Pos..." is not, and only a human can tell those two
# apart today.
if ls "$SHOTS"/*.layout.json >/dev/null 2>&1; then
    if python3 tools/layout_guard.py "$SHOTS" --newer-than "$SHOT_MARK" --quiet; then
        TOTAL_PASS=$((TOTAL_PASS + 1))
    else
        TOTAL_FAIL=$((TOTAL_FAIL + 1))
        FAILED="$FAILED layout_guard"
    fi
else
    MISSING="$MISSING layout_guard(no dumps)"
fi

# ---- the screenshots have to be different pictures -------------------------
# Gauntlet round 1 delivered four required shots that were ONE file under four
# names (md5 b598614a...), and nothing here noticed; a human reading the report
# found it. tools/shot_guard.py is that check: byte duplicates, near-duplicates
# by perceptual hash, blank frames, and a canary that must be caught or the
# comparison itself is declared broken. Judged on the VIEWPORT rectangle, not
# the whole editor screenshot - a hash over the panels mostly measures the
# inspector and calls two different rooms identical.
if [ -d "$SHOTS" ] && ls "$SHOTS"/*.png >/dev/null 2>&1; then
    if python3 tools/shot_guard.py "$SHOTS" --crop 184,150,840,463 \
            --newer-than "$SHOT_MARK" --quiet; then
        TOTAL_PASS=$((TOTAL_PASS + 1))
    else
        TOTAL_FAIL=$((TOTAL_FAIL + 1))
        FAILED="$FAILED shot_guard"
    fi
else
    MISSING="$MISSING shot_guard(no shots)"
fi

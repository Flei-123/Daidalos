#!/usr/bin/env bash
# Runs a CI command; when it fails, repeats the failed checks and the end of the
# output as an error annotation. WHY: annotations of a public repository can be
# read without a login, the job log cannot.
set -uo pipefail

log=$(mktemp)
trap 'rm -f "$log"' EXIT

"$@" 2>&1 | tee "$log"
status=${PIPESTATUS[0]}

if [ "$status" -ne 0 ]; then
    # A workflow command is one line: newlines and % travel URL-encoded.
    text=$({ grep -a 'FAIL' "$log" | head -n 30; echo '--- end of output ---'; tail -n 30 "$log"; } |
        sed 's/%/%25/g' | awk '{printf "%s%%0A", $0}')
    echo "::error title=CI command failed::$text"
fi
exit "$status"

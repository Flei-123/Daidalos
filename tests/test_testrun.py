#!/usr/bin/env python3
"""The gate of tools/testrun: counts of all lanes add up, a red suite and a lane that dies turn the run red."""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LANES = {
    "good": 'checks_suite good echo "4 checks, 0 failures"\nSTRICT=1 passed_suite also echo "3 passed, 0 failed"',
    "bad": 'STRICT=1 passed_suite broken echo "1 passed, 2 failed"\npicture shot shot_name pictures false',
    "dies": "tally 100 0\nexit 3",
}
RUN = """set -u
export TESTRUN="$1/tools/testrun"
. "$TESTRUN/lanes.sh"
run_lanes "$2" "$2" 3 good bad dies
echo "SUM $TOTAL_PASS $TOTAL_FAIL"
echo "RED$FAILED"
"""


def main():
    with tempfile.TemporaryDirectory(prefix="dai-testrun-") as tmp:
        for name, body in LANES.items():
            with open(os.path.join(tmp, name + ".sh"), "w") as lane:
                lane.write(body + "\n")
        out = subprocess.run(["bash", "-c", RUN, "run", ROOT, tmp], capture_output=True, text=True, timeout=60).stdout
    lines = out.splitlines()
    checks = {
        "counts of finished and dead lanes add up": "SUM 108 2" in lines,
        "a red suite, a failed tool and a dead lane are named": "RED broken shot_name lane:dies(died)" in lines,
        "a green suite stays green": any(line.startswith("good") and line.endswith("ok") for line in lines),
    }
    for what, ok in checks.items():
        if not ok:
            print("  FAIL %s\n%s" % (what, out))
    passed = sum(checks.values())
    print("%d passed, %d failed" % (passed, len(checks) - passed))
    return 0 if passed == len(checks) else 1


if __name__ == "__main__":
    sys.exit(main())

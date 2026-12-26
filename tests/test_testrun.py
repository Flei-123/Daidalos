#!/usr/bin/env python3
"""The gate of tools/testrun: counts of all lanes add up, a red suite and a lane that dies turn the run red."""
import os
import subprocess
import sys
import tempfile
from unittest import mock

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


def shots_judged_apart():
    """oddjobs_shots judges only its own pictures: another lane's file in the shared folder stays untouched."""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import oddjobs_shots as shots

    judged = []

    def take(folder, bakes, prefix, w, h, num, name):
        png = os.path.join(folder, "%soj-%s-%s.png" % (prefix, num, name))
        open(png, "w").close()
        return png, True, 0, []

    def guard(command, **_):
        judged.extend(os.listdir(command[2]))
        return subprocess.CompletedProcess(command, 0, "", "")

    bake = mock.Mock(summary=lambda: "stub")
    bakes = dict.fromkeys(("early", "half", "end"), bake)
    with tempfile.TemporaryDirectory(prefix="dai-testrun-") as shared:
        open(os.path.join(shared, "wide-99-other-lane.png"), "w").close()
        with mock.patch.object(shots.R, "RUNTIME", shared), mock.patch.object(shots, "take", take), \
                mock.patch.object(shots.B, "bake_all", return_value=(bakes, True)), \
                mock.patch.object(shots.subprocess, "run", guard), mock.patch("builtins.print"):
            code = shots.main(["oddjobs_shots", "--out", shared])
        delivered = len(os.listdir(shared))
    return code == 0 and len(judged) == 16 and "wide-99-other-lane.png" not in judged and delivered == 17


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
        "a suite judges only its own pictures in the shared folder": shots_judged_apart(),
    }
    for what, ok in checks.items():
        if not ok:
            print("  FAIL %s\n%s" % (what, out))
    passed = sum(checks.values())
    print("%d passed, %d failed" % (passed, len(checks) - passed))
    return 0 if passed == len(checks) else 1


if __name__ == "__main__":
    sys.exit(main())

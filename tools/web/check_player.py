#!/usr/bin/env python3
"""Gate: an exported game starts in the browser on a graphics card and keeps running.

    tools/web/check_player.py <project> [--seconds 40] [--keys Enter,KeyW] [--size 1920x1080] [--reload] [--keep <folder>] [--here]

Passes if the page reports a frame rate, the layer refused nothing and the game did not end.
The log and a picture of the last frame stay in --keep.
"""
import argparse
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import exported_page
import run_programs

REFUSALS = ("webgpu:", "page:", "exit ")


def check(project, folder, options):
    exported_page.export(project, os.path.join(folder, "bundle", "site"))
    parameters = {"report": options.seconds, "keys": options.keys, "size": options.size,
                  "reload": "1" if options.reload else None}
    reports = exported_page.open_page(folder, parameters, options.seconds * (2 if options.reload else 1) + 90,
                                      options.here)
    if options.reload:
        print("\n".join(run_programs.log_of(reports, "first")[-8:]))
    lines = run_programs.log_of(reports, "player")
    print("\n".join(lines[-40:]))
    rate = [line for line in lines if "frames per second" in line]
    bad = [line for line in lines if line.startswith(REFUSALS) and not line.startswith("page: ")]
    bad += [line for line in lines if line.startswith(("page: missing", "page: Error", "page: TypeError"))]
    return bool(rate) and not bad


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("project")
    parser.add_argument("--seconds", type=int, default=40)
    parser.add_argument("--keys", help="tapped in turn, the last one held, for example Enter,KeyW")
    parser.add_argument("--size", help="canvas pixels, for example 1920x1080")
    parser.add_argument("--reload", action="store_true", help="loads twice: saves must survive")
    parser.add_argument("--keep")
    parser.add_argument("--here", action="store_true")
    options = parser.parse_args()
    folder = os.path.abspath(options.keep) if options.keep else tempfile.mkdtemp(prefix="dai-web-player-")
    try:
        passed = check(os.path.abspath(options.project), folder, options)
    finally:
        if not options.keep:
            shutil.rmtree(folder, ignore_errors=True)
    print("PASS" if passed else "FAIL")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())

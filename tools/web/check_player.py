#!/usr/bin/env python3
"""Gate: an exported game starts in the browser on a graphics card and keeps running.

    tools/web/check_player.py <game.dpk> [--seconds 40] [--keys Enter,KeyW] [--size 1920x1080] [--keep <folder>] [--here]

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
import run_programs
from browser import visit
from export_game import export

REFUSALS = ("webgpu:", "page:", "exit ")


def check(archive, folder, options):
    bundle = os.path.join(folder, "bundle")
    site = os.path.join(bundle, "site")
    export(archive, site)
    run_programs.add_server(bundle)
    reports = os.path.join(bundle, "reports")
    shutil.rmtree(reports, ignore_errors=True)
    page = "index.html?report=%d" % options.seconds
    for name, value in (("keys", options.keys), ("size", options.size)):
        if value:
            page += "&%s=%s" % (name, value)
    limit = options.seconds + 60
    if options.here:
        visit(site, page, "done.txt", reports, seconds=limit)
    else:
        run_programs.send_to_a_card(bundle, limit, page)
    lines = run_programs.log_of(reports, "player")
    print("\n".join(lines[-40:]))
    rate = [line for line in lines if "frames per second" in line]
    bad = [line for line in lines if line.startswith(REFUSALS) and line not in rate]
    return bool(rate) and not bad


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("archive")
    parser.add_argument("--seconds", type=int, default=40)
    parser.add_argument("--keys", help="tapped in turn, the last one held, for example Enter,KeyW")
    parser.add_argument("--size", help="canvas pixels, for example 1920x1080")
    parser.add_argument("--keep")
    parser.add_argument("--here", action="store_true")
    options = parser.parse_args()
    folder = os.path.abspath(options.keep) if options.keep else tempfile.mkdtemp(prefix="dai-web-player-")
    try:
        passed = check(os.path.abspath(options.archive), folder, options)
    finally:
        if not options.keep:
            shutil.rmtree(folder, ignore_errors=True)
    print("PASS" if passed else "FAIL")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())

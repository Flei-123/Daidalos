#!/usr/bin/env python3
"""Gate: the renderer's own tests, unchanged, in the browser.

    tools/web/check_renderer_tests.py [test_name...] [--keep <folder>] [--here]

Needs tools/build_shaders.sh and emsdk; run_programs.py says which machine draws.
"""
import argparse
import glob
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import run_programs

# What the browser build does not have yet: windows, and the mnemosyne asset store.
NOT_IN_THE_BROWSER = ("test_window", "test_window_two", "test_anim", "test_assets")


# The files the tests open, put where they look for them.
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
PRELOADED = ("tests/data@/tests/data", "assets/test@/assets/test", FONT + "@" + FONT)


def renderer_tests():
    found = []
    for path in sorted(glob.glob(os.path.join(ROOT, "tests", "test_*.cpp"))):
        with open(path) as f:
            if "dai_render_create" in f.read():
                found.append(os.path.basename(path)[:-len(".cpp")])
    return [name for name in found if name not in NOT_IN_THE_BROWSER]


def verdict(log):
    refused = [line for line in log if line.startswith("webgpu:")]
    passed = "exit 0" in log and not refused
    return passed, refused


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("tests", nargs="*")
    parser.add_argument("--keep")
    parser.add_argument("--here", action="store_true")
    parser.add_argument("--seconds", type=int, default=600)
    options = parser.parse_args()
    names = options.tests or renderer_tests()
    preload = " ".join("--preload-file " + p for p in PRELOADED)
    os.environ["DAI_WEB_LINK_FLAGS"] = os.environ.get("DAI_WEB_LINK_FLAGS", "") + " " + preload
    run_programs.build(["tests/%s.cpp" % n for n in names])
    with tempfile.TemporaryDirectory() as temporary:
        folder = os.path.abspath(options.keep or temporary)
        os.makedirs(folder, exist_ok=True)
        programs = [{"name": n, "arguments": [], "pictures": []} for n in names]
        reports = run_programs.run(folder, programs, seconds=options.seconds, here=options.here)
        failed = []
        for name in names:
            passed, refused = verdict(run_programs.log_of(reports, name))
            print("%-28s %s%s" % (name, "ok" if passed else "FAILED", "  %d refusals" % len(refused) if refused else ""))
            if not passed:
                failed.append(name)
    print("%d of %d passed" % (len(names) - len(failed), len(names)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

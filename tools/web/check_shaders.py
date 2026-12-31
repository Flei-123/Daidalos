#!/usr/bin/env python3
"""Gate: every shader translates to WGSL, fits WebGPU's limits and is accepted by a browser.

    tools/web/check_shaders.py        (after tools/build_shaders.sh)
"""
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from browser import visit

# Samplers cannot be raised in practice, sampled textures can (the standard is 16).
MAX_SAMPLERS = 16
MAX_TEXTURES = 48


def translate(folder):
    # .units.spv asks ray hardware, which no browser offers
    binaries = [f for f in glob.glob(os.path.join(ROOT, "shaders", "*.spv")) if not f.endswith(".units.spv")]
    if not binaries:
        sys.exit("no shaders/*.spv: run tools/build_shaders.sh first")
    subprocess.run([sys.executable, os.path.join(HERE, "shaders", "to_wgsl.py"), *binaries, folder], check=True)
    return sorted(f for f in os.listdir(folder) if f.endswith(".wgsl"))


def over_limits(folder, name):
    with open(os.path.join(folder, name)) as f:
        text = f.read()
    samplers = len(re.findall(r": sampler(?:_comparison)?;", text))
    textures = len(re.findall(r"var \w+: texture_", text))
    found = []
    if samplers > MAX_SAMPLERS:
        found.append("%s: %d samplers" % (name, samplers))
    if textures > MAX_TEXTURES:
        found.append("%s: %d textures" % (name, textures))
    if "var<immediate>" in text:
        found.append("%s: immediate data" % name)
    return found


def main():
    with tempfile.TemporaryDirectory() as folder:
        names = translate(folder)
        problems = [p for name in names for p in over_limits(folder, name)]
        shutil.copy(os.path.join(HERE, "check_shaders.html"), folder)
        with open(os.path.join(folder, "shaders.json"), "w") as f:
            json.dump(names, f)
        reports = os.path.join(folder, "reports")
        if not visit(folder, "check_shaders.html", "shaders", reports, seconds=90, software=True):
            sys.exit("the browser did not report")
        with open(os.path.join(reports, "shaders")) as f:
            verdict = json.load(f)
    problems += verdict["problems"]
    for note in verdict["unchecked"]:
        print("   -- not judged here, " + note)
    for problem in problems:
        print("   !! " + problem)
    print("%d shaders, %d not judged, %d problems" % (len(names), len(verdict["unchecked"]), len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())

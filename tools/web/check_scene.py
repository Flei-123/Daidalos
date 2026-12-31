#!/usr/bin/env python3
"""Gate: the browser draws the scene of tests/web_scene.cpp like the native renderer does.

    tools/web/check_scene.py [--keep <folder>] [--browser <program>] [--here]

Needs ./build.sh (the native renderer), tools/build_shaders.sh and emsdk. The browser needs a
real graphics card (SwiftShader has neither dual source blending nor 48 textures per stage), so
bin/heavy sends the page to a machine that has one; --here uses this machine's card instead.
DAI_WINDOWS_PYTHON and DAI_WINDOWS_BROWSER name the Python and the browser there, where
`py` or the installed browser does not start under the job's account.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

import numpy
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from browser import visit

# Two drivers never agree to the last bit; these are far below anything visible.
MAX_MEAN_DIFFERENCE = 2.0
MAX_CLEARLY_DIFFERENT = 0.01    # share of pixels off by more than CLEARLY
CLEARLY = 24
HEAVY = os.environ.get("DAI_HEAVY", "/root/jarvis/bin/heavy")


def native_picture(folder):
    program = os.path.join(folder, "web_scene")
    subprocess.run(["g++", "-std=c++17", "-O2", "-Iinclude", "tests/web_scene.cpp", "build/libdaidalos_vk.a", "build/libdaidalos.a", "build/libdaidalos_vk.a",
                    "../aulos/build/libaulos.a", "../talos/build/libtalos.a",
                    "-lvulkan", "-lpthread", "-o", program], check=True, cwd=ROOT)
    picture = os.path.join(folder, "native.ppm")
    subprocess.run([program, picture], check=True, cwd=ROOT)
    return picture


def browser_picture(folder, here, browser):
    subprocess.run(["bash", os.path.join(HERE, "build_renderer.sh"), "tests/web_scene.cpp", "scene"], check=True, cwd=ROOT)
    bundle = os.path.join(folder, "bundle")
    site = os.path.join(bundle, "site")
    shutil.copytree(os.path.join(ROOT, "build", "web", "render"), site, dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns("obj", "include", "wgsl", "shaders", "*.cpp"))
    shutil.copy(os.path.join(HERE, "scene", "page.html"), site)
    reports = os.path.join(bundle, "reports")
    if here:
        visit(site, "page.html", "log.txt", reports, seconds=120, browser=browser)
    else:
        send_to_a_card(bundle)
    log = os.path.join(reports, "log.txt")
    if not os.path.exists(log):
        sys.exit("the browser never answered")
    with open(log, errors="replace") as f:
        print(f.read()[-4000:])
    picture = os.path.join(reports, "picture.ppm")
    if not os.path.exists(picture):
        sys.exit("the browser drew no picture")
    return picture, log


def send_to_a_card(bundle):
    os.makedirs(os.path.join(bundle, "web"), exist_ok=True)
    for name in ("browser.py", "serve.py"):
        shutil.copy(os.path.join(HERE, name), os.path.join(bundle, "web"))
    command = os.environ.get("DAI_WINDOWS_PYTHON", "py") + " web\\browser.py site page.html log.txt --reports reports --seconds 120"
    if os.environ.get("DAI_WINDOWS_BROWSER"):
        command += ' --browser "%s"' % os.environ["DAI_WINDOWS_BROWSER"]
    subprocess.run([HEAVY, "--anywhere", "--gpu", "--send", "site", "--send", "web", "--fetch", "reports",
                    "--windows", command], cwd=bundle)


def differences(a, b):
    first, second = (numpy.asarray(Image.open(p).convert("RGB"), dtype=numpy.int16) for p in (a, b))
    if first.shape != second.shape:
        sys.exit("the pictures differ in size: %s %s" % (first.shape, second.shape))
    off = numpy.abs(first - second)
    return off.mean(), (off.max(axis=2) > CLEARLY).mean(), off


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--keep")
    parser.add_argument("--browser")
    parser.add_argument("--here", action="store_true")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory() as temporary:
        folder = os.path.abspath(options.keep or temporary)
        os.makedirs(folder, exist_ok=True)
        native = native_picture(folder)
        web, log = browser_picture(folder, options.here, options.browser)
        with open(log) as f:
            refused = [line for line in f if line.startswith("webgpu:")]
        mean, share, off = differences(native, web)
        Image.open(native).save(os.path.join(folder, "native.png"))
        Image.open(web).save(os.path.join(folder, "browser.png"))
        Image.fromarray(numpy.minimum(off * 4, 255).astype(numpy.uint8)).save(os.path.join(folder, "difference.png"))
    print("mean difference %.2f of 255, %.2f %% of pixels clearly different, %d refusals"
          % (mean, share * 100, len(refused)))
    return 0 if mean <= MAX_MEAN_DIFFERENCE and share <= MAX_CLEARLY_DIFFERENT and not refused else 1


if __name__ == "__main__":
    sys.exit(main())

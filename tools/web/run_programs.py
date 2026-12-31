"""Builds programs that draw with the renderer for the browser and runs them on a graphics card.

SwiftShader has neither dual source blending nor 48 textures per stage, so bin/heavy sends the
pages to a machine with a real card; here=True uses this machine's card instead.
DAI_WINDOWS_PYTHON and DAI_WINDOWS_BROWSER name the Python and the browser there, where `py` or
the installed browser does not start under the job's account.
"""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from browser import visit

HEAVY = os.environ.get("DAI_HEAVY", "/root/jarvis/bin/heavy")
SITE = os.path.join(ROOT, "build", "web", "render")


def build(sources):
    subprocess.run(["bash", os.path.join(HERE, "build_renderer.sh"), *sources], check=True, cwd=ROOT)


def bundle_of(folder, programs):
    bundle = os.path.join(folder, "bundle")
    site = os.path.join(bundle, "site")
    os.makedirs(site, exist_ok=True)
    for program in programs:
        for suffix in (".js", ".wasm", ".data"):
            file = os.path.join(SITE, program["name"] + suffix)
            if suffix != ".data" or os.path.exists(file):     # .data: only with preloaded files
                shutil.copy(file, site)
    shutil.copy(os.path.join(HERE, "scene", "page.html"), site)
    with open(os.path.join(site, "programs.json"), "w") as f:
        json.dump(programs, f)
    add_server(bundle)
    return bundle


def add_server(bundle):
    """What the other machine needs to serve the site and open a browser on it."""
    os.makedirs(os.path.join(bundle, "web"), exist_ok=True)
    for name in ("browser.py", "serve.py"):
        shutil.copy(os.path.join(HERE, name), os.path.join(bundle, "web"))


def send_to_a_card(bundle, seconds, page="page.html"):
    # quoted: & would end the command in cmd.exe
    command = '%s web\\browser.py site "%s" done.txt --reports reports --seconds %d' % (
        os.environ.get("DAI_WINDOWS_PYTHON", "py"), page, seconds)
    if os.environ.get("DAI_WINDOWS_BROWSER"):
        command += ' --browser "%s"' % os.environ["DAI_WINDOWS_BROWSER"]
    subprocess.run([HEAVY, "--anywhere", "--gpu", "--send", "site", "--send", "web", "--fetch", "reports",
                    "--windows", command], cwd=bundle)


def run(folder, programs, seconds=120, here=False, browser=None):
    """programs: [{"name", "arguments", "pictures"}]; returns the folder with their logs."""
    bundle = bundle_of(folder, programs)
    reports = os.path.join(bundle, "reports")
    shutil.rmtree(reports, ignore_errors=True)
    if here:
        visit(os.path.join(bundle, "site"), "page.html", "done.txt", reports, seconds=seconds, browser=browser)
    else:
        send_to_a_card(bundle, seconds)
    if not os.path.exists(os.path.join(reports, "done.txt")):
        print("the browser did not finish all programs")
    return reports


def log_of(reports, name):
    path = os.path.join(reports, name + ".txt")
    if not os.path.exists(path):
        return ["page: no log"]
    with open(path, errors="replace") as f:
        return f.read().splitlines()

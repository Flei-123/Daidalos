#!/usr/bin/env python3
"""Opens a page in a browser without a window and waits until it reports.

    tools/web/browser.py <folder> <page> <report> [--seconds 60] [--software] [--reports <folder>] [--browser <program>]

The page is done once it sent <report> (POST /report/<report>, see serve.py). Prints the reports
folder. --software draws without a graphics card, as the test server has none.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from serve import server

# Chrome before Edge: Edge does not start under a Windows service account
BROWSERS = ("chromium", "google-chrome", "chrome",
            r"C:\Program Files\Google\Chrome\Application\chrome.exe",
            "msedge", r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe")
PLAIN = ["--headless=new", "--no-first-run", "--no-default-browser-check", "--enable-unsafe-webgpu",
         "--autoplay-policy=no-user-gesture-required", "--window-size=1280,720", "--hide-scrollbars",
         "--do-not-de-elevate"]         # Windows: else an administrator's browser leaves and starts a second one
SOFTWARE = ["--no-sandbox", "--disable-dev-shm-usage", "--enable-features=Vulkan", "--use-vulkan=native",
            "--ignore-gpu-blocklist", "--use-webgpu-adapter=default"]
LAVAPIPE = "/usr/share/vulkan/icd.d/lvp_icd.x86_64.json"


def find_browser():
    found = next(filter(None, map(shutil.which, BROWSERS)), None)
    if not found:
        sys.exit("no Chromium, Chrome or Edge here (name one with --browser)")
    return found


def visit(folder, page, report, reports, seconds=60, software=False, browser=None):
    """True once <report> came in."""
    web = server(folder, reports=reports)
    threading.Thread(target=web.serve_forever, daemon=True).start()
    wanted = os.path.join(reports, report)
    environment = dict(os.environ, VK_ICD_FILENAMES=LAVAPIPE) if software else None
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
        process = subprocess.Popen([browser or find_browser(), *PLAIN, *(SOFTWARE if software else []), "--user-data-dir=" + profile,
                                    "http://localhost:%d/%s" % (web.server_port, page)],
                                   env=environment, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            until = time.monotonic() + seconds
            while not os.path.exists(wanted) and time.monotonic() < until and process.poll() is None:
                time.sleep(0.1)
        finally:
            process.terminate()
            process.wait()
            web.shutdown()
    return os.path.exists(wanted)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder")
    parser.add_argument("page")
    parser.add_argument("report")
    parser.add_argument("--seconds", type=float, default=60)
    parser.add_argument("--software", action="store_true")
    parser.add_argument("--reports")
    parser.add_argument("--browser")
    o = parser.parse_args()
    reports = o.reports or tempfile.mkdtemp(prefix="dai-web-")
    came = visit(o.folder, o.page, o.report, reports, o.seconds, o.software, o.browser)
    print(reports)
    return 0 if came else 1


if __name__ == "__main__":
    sys.exit(main())

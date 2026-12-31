#!/usr/bin/env python3
"""Gate: an exported game drives in the browser as it does natively.

    tools/web/check_drive.py [<project>] [--keep <folder>] [--here]

Both run the same keys for the same ticks without a window, log where the car is and record the
mixer. Passes if it accelerates, turns and brakes, and both paths and both recordings agree. Needs tools/build_runtime.sh and
tools/web/build_player.sh.
"""
import argparse
import array
import math
import os
import shutil
import subprocess
import sys
import tempfile
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import exported_page
import run_programs

RUNTIME = os.path.join(run_programs.ROOT, "build", "daidalos_runtime")
FRAMES = 900
TICK = 1.0 / 60
# throttle from 1 s to 10 s, steering left for a second in it, then the brake
PLAN = ["--headless", str(FRAMES), "--trace", "Car", "--press", "enter:10-12", "--press", "w:60-600",
        "--press", "a:240-300", "--press", "s:600-660"]
AGREE_METRES = 0.5
PAGE_SECONDS = 30
LOUD_ENOUGH = 0.01              # rms of full scale
AGREE_SOUND = 0.1               # rms of the difference, as a share of the native signal's


def path_of(lines):
    """{frame: (x, z)} from the TRACE lines of a run."""
    fields = (line.split() for line in lines if line.startswith("TRACE "))
    return {int(f[1]): (float(f[2]), float(f[4])) for f in fields}


def speeds(path):
    """{frame: metres per second} over the stretch before each entry."""
    frames = sorted(path)
    return {b: math.dist(path[a], path[b]) / ((b - a) * TICK) for a, b in zip(frames, frames[1:])}


def samples(path):
    with wave.open(path) as f:
        return array.array("h", f.readframes(f.getnframes()))


def rms(values):
    return math.sqrt(sum(v * v for v in values) / max(1, len(values))) / 32768


def judge_sound(native, web):
    loud = rms(native)
    apart = rms([a - b for a, b in zip(native, web)])
    print("sound: native rms %.3f, web rms %.3f, difference %.4f over %d samples" % (loud, rms(web), apart, len(web)))
    if len(native) != len(web) or loud < LOUD_ENOUGH:
        return "no comparable sound"
    return "browser and native sound differently" if apart > AGREE_SOUND * loud else ""


def judge(native, web):
    if not native or sorted(native) != sorted(web):
        return "the two runs did not log the same frames (%d native, %d web)" % (len(native), len(web))
    speed = speeds(web)
    fastest, braked = max(speed.values()), speed[660]
    turned = abs(web[360][0] - web[240][0])
    apart = max(math.dist(native[f], web[f]) for f in native)
    print("web: %.1f m driven, top %.1f km/h, %.1f km/h after braking, %.1f m sideways while steering; "
          "native and web at most %.3f m apart" % (sum(speed.values()) * 30 * TICK, fastest * 3.6, braked * 3.6,
                                                    turned, apart))
    if fastest < 10 or turned < 2 or braked > fastest / 2:
        return "the car does not accelerate, steer and brake"
    if apart > AGREE_METRES:
        return "browser and native drive differently"
    return ""


def check(project, folder, here):
    site = os.path.join(folder, "bundle", "site")
    exported_page.export(project, site)
    heard = os.path.join(folder, "native.wav")
    native = subprocess.run([RUNTIME, os.path.join(site, "game.dpk"), "--save-dir", os.path.join(folder, "saves"),
                             "--audio-dump", heard, *PLAN], capture_output=True, text=True,
                            timeout=120).stdout.splitlines()
    parameters = {"report": PAGE_SECONDS, "args": ",".join(["--audio-dump", "/dump.wav", *PLAN]), "post": "/dump.wav"}
    reports = exported_page.open_page(folder, parameters, PAGE_SECONDS + 90, here)
    failure = judge(path_of(native), path_of(run_programs.log_of(reports, "player")))
    dumped = os.path.join(reports, "game_file")
    if failure or not os.path.exists(dumped):
        return failure or "the page sent no recording"
    return judge_sound(samples(heard), samples(dumped))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("project", nargs="?", default=os.path.join("examples", "proving_ground", "project"))
    parser.add_argument("--keep")
    parser.add_argument("--here", action="store_true")
    options = parser.parse_args()
    folder = os.path.abspath(options.keep) if options.keep else tempfile.mkdtemp(prefix="dai-web-drive-")
    try:
        failure = check(os.path.abspath(options.project), folder, options.here)
    finally:
        if not options.keep:
            shutil.rmtree(folder, ignore_errors=True)
    print("FAIL: " + failure if failure else "PASS")
    return 1 if failure else 0


if __name__ == "__main__":
    sys.exit(main())

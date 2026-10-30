#!/usr/bin/env python3
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import oddjobs_run as R

SHOTS = [("00", "tower"), ("01", "card"), ("02", "base"), ("03", "aim"), ("04", "shop"), ("05", "truck"), ("06", "half"), ("07", "ending")]
SIZES = [("", 1280, 720), ("wide-", 1920, 1080)]
FRAMES = 150


def take(out_dir, prefix, w, h, num, name):
    fields = {"autoplay": False, "seed": 1, "fresh": True, "autoSteps": 1, "shot": name}
    work, proj = R.make_copy(fields, w, h, tag="oj-shot")
    png = os.path.join(out_dir, "%soj-%s-%s.png" % (prefix, num, name))
    if os.path.exists(png):
        os.remove(png)
    rc, out = R.run(proj, FRAMES, os.path.join(work, "saves"), shot=png, timeout=600)
    R.cleanup(work)
    ok = rc == 0 and os.path.exists(png) and "-> ok" in out
    errs = [ln for ln in out.splitlines() if "error" in ln.lower() and "XDG_RUNTIME_DIR" not in ln]
    return png, ok, rc, errs


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(R.ROOT, ".gauntlet-shots"))
    ap.add_argument("--jobs", type=int, default=4)
    args = ap.parse_args(argv[1:])
    if not os.path.exists(R.RUNTIME):
        print("oddjobs_shots: build/daidalos_runtime missing (tools/build_runtime.sh linux)")
        return 2
    os.makedirs(args.out, exist_ok=True)
    mark = tempfile.NamedTemporaryFile(prefix="oj-shotmark-", delete=False)
    mark.close()
    jobs = [(p, w, h, num, name) for p, w, h in SIZES for num, name in SHOTS]
    fails = 0
    with ThreadPoolExecutor(args.jobs) as ex:
        futs = [ex.submit(take, args.out, *j) for j in jobs]
        for f in futs:
            png, ok, rc, errs = f.result()
            fails += 0 if ok else 1
            print("  [%s] %s%s" % ("pass" if ok else "FAIL", os.path.relpath(png, R.ROOT), "" if ok else " rc=%d" % rc))
            for e in errs[:4]:
                print("      " + e)
    names = ",".join("%soj-%s-%s.png" % (p, num, name) for p, _, _ in SIZES for num, name in SHOTS)
    guard = subprocess.run([sys.executable, os.path.join(R.ROOT, "tools", "shot_guard.py"), args.out, "--expect", names,
                            "--newer-than", mark.name], capture_output=True, text=True)
    os.unlink(mark.name)
    for ln in guard.stdout.splitlines()[-14:]:
        print("  guard: " + ln)
    total = len(jobs) + 1
    fails += 0 if guard.returncode == 0 else 1
    if fails:
        print("FAIL: %d checks, %d failures" % (total, fails))
        return 1
    print("ok: %d checks, 0 failures" % total)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

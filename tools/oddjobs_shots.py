#!/usr/bin/env python3
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import oddjobs_run as R
import oddjobs_bake as B

SHOTS = [("00", "tower"), ("01", "card"), ("02", "base"), ("03", "aim"), ("04", "shop"), ("05", "truck"), ("06", "half"), ("07", "ending")]
SIZES = [("", 1280, 720), ("wide-", 1920, 1080)]
FRAMES = 150
FROM_BAKE = {"truck": "half", "half": "half", "ending": "end"}


def take(out_dir, bakes, prefix, w, h, num, name):
    bake = bakes.get(FROM_BAKE.get(name, ""))
    fields = {"autoplay": False, "seed": B.SEED if bake else 1, "fresh": bake is None, "autoSteps": 1, "shot": name}
    work, proj = R.make_copy(fields, w, h, tag="oj-shot")
    saves = os.path.join(work, "saves")
    if bake:
        shutil.copytree(bake.save, saves)
    png = os.path.join(out_dir, "%soj-%s-%s.png" % (prefix, num, name))
    rc, out = R.run(proj, FRAMES, saves, shot=png, timeout=600)
    R.cleanup(work)
    ok = rc == 0 and os.path.exists(png) and "-> ok" in out
    if bake:
        ok = ok and "loaded=1" in out and "needs a save" not in out
    errs = [ln for ln in out.splitlines() if "error" in ln.lower() and "XDG_RUNTIME_DIR" not in ln]
    return png, ok, rc, errs


def publish(staging, out_dir, names):
    # A stale picture must not survive a shot that failed this time.
    for name in names:
        target = os.path.join(out_dir, name)
        if os.path.exists(target):
            os.remove(target)
        if os.path.exists(os.path.join(staging, name)):
            shutil.move(os.path.join(staging, name), target)


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(R.ROOT, ".gauntlet-shots"))
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--bake-cache", default=os.path.join(R.ROOT, "build", "oddjobs_bakes"))
    ap.add_argument("--no-cache", action="store_true")
    args = ap.parse_args(argv[1:])
    if not os.path.exists(R.RUNTIME):
        print("oddjobs_shots: build/daidalos_runtime missing (tools/build_runtime.sh linux)")
        return 2
    os.makedirs(args.out, exist_ok=True)
    # Other test lanes write into args.out at the same time, so the pictures are judged in a folder of their own.
    staging = tempfile.mkdtemp(prefix="oj-shots-")
    bake_root = tempfile.mkdtemp(prefix="oj-bakes-")
    print("-- autoplay seed=%d, %d steps per frame: the saves the truck, half and ending shots load" % (B.SEED, B.STEPS))
    bakes, cached = B.bake_all(bake_root, None if args.no_cache else args.bake_cache)
    for k in ("early", "half", "end"):
        print("  %s%s" % (bakes[k].summary(), " (cached run)" if cached else ""))
    jobs = [(p, w, h, num, name) for p, w, h in SIZES for num, name in SHOTS]
    fails = 0
    with ThreadPoolExecutor(args.jobs) as ex:
        futs = [ex.submit(take, staging, bakes, *j) for j in jobs]
        for f in futs:
            png, ok, rc, errs = f.result()
            fails += 0 if ok else 1
            print("  [%s] %s%s" % ("pass" if ok else "FAIL", os.path.basename(png), "" if ok else " rc=%d" % rc))
            for e in errs[:4]:
                print("      " + e)
    names = ["%soj-%s-%s.png" % (p, num, name) for p, _, _ in SIZES for num, name in SHOTS]
    guard = subprocess.run([sys.executable, os.path.join(R.ROOT, "tools", "shot_guard.py"), staging,
                            "--expect", ",".join(names)], capture_output=True, text=True)
    publish(staging, args.out, names)
    shutil.rmtree(staging, ignore_errors=True)
    shutil.rmtree(bake_root, ignore_errors=True)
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

#!/usr/bin/env python3
import argparse
import json
import math
import os
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import oddjobs_run as R

MOBILITY = {"ladder": {"p1": "0", "p2": "0"}, "harness": {"p1": "1", "p2": "0"},
            "lift+harness": {"p2": "1"}, "jetpack": {"p2": "1", "p3": "1"}}


class Checks:
    def __init__(self):
        self.n = 0
        self.fails = 0

    def check(self, ok, what):
        self.n += 1
        if not ok:
            self.fails += 1
        print("  [%s] %s" % ("pass" if ok else "FAIL", what))
        return ok


def run_auto(seed, secs, steps, tag):
    fields = {"autoplay": True, "seed": seed, "fresh": True, "autoSteps": steps, "stopAt": secs, "selfTest": True}
    work, proj = R.make_copy(fields, tag=tag)
    save = os.path.join(work, "saves")
    frames = int(math.ceil(secs * 60.0 / steps)) + 30
    rc, out = R.run(proj, frames, save)
    return work, save, rc, out


def run_load(save):
    work, proj = R.make_copy({"autoplay": False, "seed": 1}, tag="oj-load")
    rc, out = R.run(proj, 5, save)
    R.cleanup(work)
    return rc, out


def first(lines, prefix):
    for ln in lines:
        if ln.startswith(prefix):
            return R.kv(ln)
    return None


def check_tests(C, lines):
    tests = [ln for ln in lines if ln.startswith("OJ test ")]
    C.check(len(tests) >= 9, "self tests reported: %d" % len(tests))
    bad = [t for t in tests if " pass=1" not in t]
    C.check(not bad, "all self tests pass (%d failing)" % len(bad))
    for t in bad:
        print("      " + t)
    ref = first(lines, "OJ test refuse ")
    ok = bool(ref) and ref.get("label", "") != "" and ref["label"] in ref.get("hint", "") and ref.get("blocker", "-1") != "-1"
    C.check(ok, "load-bearing girder %s refused its last bolt, blocker %s, hint: %s" %
            (ref and ref.get("gid"), ref and ref.get("blocker"), ref and ref.get("hint")))
    rel = first(lines, "OJ test release ")
    C.check(bool(rel) and rel.get("pass") == "1", "same girder released after %s girders above it came down" % (rel and rel.get("above")))
    mob = {}
    for ln in lines:
        if ln.startswith("OJ test mobility "):
            d = R.kv(ln)
            mob[d.get("set")] = d
    for name, want in MOBILITY.items():
        got = mob.get(name, {})
        ok = all(got.get(k) == v for k, v in want.items())
        C.check(ok, "mobility %-12s cap=%s %s" % (name, got.get("cap"), " ".join("%s=%s" % (k, got.get(k)) for k in sorted(want))))


def check_progress(C, lines):
    stats = [R.kv(ln) for ln in lines if ln.startswith("OJ stats ")]
    buys = [R.kv(ln) for ln in lines if ln.startswith("OJ buy ")]
    falls = [R.kv(ln) for ln in lines if ln.startswith("OJ fall ")]
    sells = [R.kv(ln) for ln in lines if ln.startswith("OJ sell ")]
    climbs = [R.kv(ln) for ln in lines if ln.startswith("OJ climb ")]
    earned = [int(s["earned"]) for s in stats]
    money = [int(s["money"]) for s in stats]
    C.check(len(stats) >= 20, "stats lines: %d" % len(stats))
    rising = all(b >= a for a, b in zip(earned, earned[1:])) and earned and earned[-1] > earned[0]
    C.check(bool(rising), "money earned rises: %s -> %s (cash %s -> %s, peak %s)" %
            (earned[0] if earned else "?", earned[-1] if earned else "?", money[0] if money else "?",
             money[-1] if money else "?", max(money) if money else "?"))
    C.check(len(buys) >= 2, "upgrades bought: %d (%s)" % (len(buys), ", ".join("%s $%s at %ss" % (b["item"], b["price"], b["t"]) for b in buys)))
    down = max([int(f["down"]) for f in falls] or [0])
    C.check(down >= 20, "girders down: %d, sold at the truck: %d" % (down, len(sells)))
    pct = float(stats[-1]["pct"]) if stats else 0.0
    C.check(pct > 0, "tower gone: %.1f %%" % pct)
    over = [c for c in climbs if int(c["y"]) > int(c["cap"])]
    top = max([int(c["y"]) for c in climbs] or [0])
    C.check(not over and top > 5, "climbed to %d m, never above the mobility cap (%d violations)" % (top, len(over)))


def save_file(save):
    try:
        with open(os.path.join(save, "oddjobs_job1.sav")) as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def check_save_fields(C, saved, loaded, data):
    keys = ("t", "earned", "money")
    ok = saved is not None and loaded is not None and all(saved.get(k) is not None and saved.get(k) == loaded.get(k) for k in keys)
    C.check(ok, "loaded state equals the save line: %s" %
            ", ".join("%s %s -> %s" % (k, saved and saved.get(k), loaded and loaded.get(k)) for k in keys))
    ok = data is not None and saved is not None and "%.1f" % float(data.get("t", -1)) == saved.get("t") and \
        str(data.get("earned")) == saved.get("earned") and str(data.get("money")) == saved.get("money") and \
        isinstance(data.get("pl"), dict) and len(data["pl"].get("pos", [])) == 3
    C.check(ok, "save file holds t=%s earned=%s money=%s player=%s, %d girder poses" %
            (data and "%.1f" % float(data.get("t", -1)), data and data.get("earned"), data and data.get("money"),
             data and data.get("pl", {}).get("pos") and ",".join("%.2f" % v for v in data["pl"]["pos"]),
             len(data.get("gp", [])) if data else 0))


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--secs", type=int, default=900)
    ap.add_argument("--steps", type=int, default=4)
    args = ap.parse_args(argv[1:])
    if not os.path.exists(R.RUNTIME):
        print("oddjobs_check: build/daidalos_runtime missing (tools/build_runtime.sh linux)")
        return 2
    C = Checks()
    print("-- run A and A': autoplay seed=%d, %d s simulated, %d steps per frame" % (args.seed, args.secs, args.steps))
    with ThreadPoolExecutor(2) as ex:
        fa = ex.submit(run_auto, args.seed, args.secs, args.steps, "oj-a")
        fb = ex.submit(run_auto, args.seed, args.secs, args.steps, "oj-a2")
        wa, sa, rca, outa = fa.result()
        wb, sb, rcb, outb = fb.result()
    la, lb = R.oj_lines(outa), R.oj_lines(outb)
    C.check(rca == 0 and first(la, "OJ ready ") is not None, "run A started the game (rc=%d, %d OJ lines)" % (rca, len(la)))
    check_tests(C, la)
    check_progress(C, la)
    saved = first(la, "OJ saved ")
    C.check(saved is not None, "run A saved at t=%s digest=%s" % (saved and saved.get("t"), saved and saved.get("digest")))
    same = la == lb and len(la) > 0
    diff = next((i for i, (x, y) in enumerate(zip(la, lb)) if x != y), min(len(la), len(lb)))
    C.check(same, "run A' identical to run A: %d vs %d OJ lines%s" % (len(la), len(lb), "" if same else ", first difference at line %d" % diff))
    print("-- run B: autoplay off, loading run A's save")
    data = save_file(sa)
    rcl, outl = run_load(sa)
    loaded = first(R.oj_lines(outl), "OJ loaded ")
    ready = first(R.oj_lines(outl), "OJ ready ")
    ok = rcl == 0 and ready is not None and ready.get("loaded") == "1" and loaded is not None and saved is not None and loaded.get("digest") == saved.get("digest")
    C.check(ok, "save -> load round trip: saved %s, loaded %s (money=%s bolts=%s down=%s)" %
            (saved and saved.get("digest"), loaded and loaded.get("digest"), loaded and loaded.get("money"),
             loaded and loaded.get("bolts"), loaded and loaded.get("down")))
    check_save_fields(C, saved, loaded, data)
    R.cleanup(wa)
    R.cleanup(wb)
    if C.fails:
        print("FAIL: %d checks, %d failures" % (C.n, C.fails))
        return 1
    print("ok: %d checks, 0 failures" % C.n)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

import hashlib
import json
import math
import os
import shutil
import time

import oddjobs_run as R

SEED = 7
STEPS = 240
EARLY_T = 900
HALF_PCT = 50.0
CHUNK = 900
END_CHUNK = 3600
LIMIT_T = 60000
SHOT_ONLY = ("oj_scenario.js",)


class Bake:
    def __init__(self, name, save, lines):
        self.name = name
        self.save = save
        self.lines = lines
        stats = [R.kv(ln) for ln in lines if ln.startswith("OJ stats ")]
        saved = [R.kv(ln) for ln in lines if ln.startswith("OJ saved ")]
        done = [R.kv(ln) for ln in lines if ln.startswith("OJ done ")]
        self.stats = stats[-1] if stats else {}
        self.t = float(done[-1]["t"]) if done else (float(saved[-1]["t"]) if saved else 0.0)
        self.digest = saved[-1].get("digest", "") if saved else ""
        self.done = done[-1] if done else None

    def pct(self):
        return float(self.stats.get("pct", "0"))

    def summary(self):
        if self.done:
            d = self.done
            return "%s: OJ done t=%s bolts=%s money=%s, last stats: earned=%s down=%s sold=%s" % (
                self.name, d.get("t"), d.get("bolts"), d.get("money"), self.stats.get("earned"), self.stats.get("down"),
                self.stats.get("sold"))
        s = self.stats
        return "%s: t=%.1f money=%s earned=%s tool=%s mobility=%s bolts=%s down=%s sold=%s pct=%s" % (
            self.name, self.t, s.get("money"), s.get("earned"), s.get("tool"), s.get("mobility"), s.get("bolts"),
            s.get("down"), s.get("sold"), s.get("pct"))


def autoplay(work_root, name, stop_at, start=None):
    fields = {"autoplay": True, "seed": SEED, "fresh": start is None, "autoSteps": STEPS, "stopAt": stop_at}
    work, proj = R.make_copy(fields, tag="oj-bake-" + name)
    save = os.path.join(work_root, name)
    if start is not None:
        shutil.copytree(start.save, save)
    t0 = start.t if start is not None else 0.0
    frames = int(math.ceil((stop_at - t0) * 60.0 / STEPS)) + 30
    wall = time.time()
    rc, out = R.run(proj, frames, save, timeout=3600)
    R.cleanup(work)
    lines = R.oj_lines(out)
    if rc != 0:
        raise RuntimeError("bake %s: runtime rc=%d" % (name, rc))
    prev = start.lines if start is not None else []
    b = Bake(name, save, prev + lines)
    print("  bake %-12s t=%7.1f pct=%5s %s(%.0f s wall)" % (name, b.t, b.stats.get("pct"), "done " if b.done else "",
                                                           time.time() - wall), flush=True)
    return b


def until(work_root, name, start, want, chunk):
    cur = start
    while not want(cur):
        if cur.done or cur.t >= LIMIT_T:
            raise RuntimeError("bake %s: autoplay stalled at t=%.1f" % (name, cur.t))
        cur = autoplay(work_root, "%s-%d" % (name, int(cur.t)), cur.t + chunk, cur)
    final = os.path.join(work_root, name)
    shutil.copytree(cur.save, final)
    return Bake(name, final, cur.lines)


def bake_key():
    h = hashlib.sha1(("%d %d %d %.1f %d %d" % (SEED, STEPS, EARLY_T, HALF_PCT, CHUNK, END_CHUNK)).encode())
    for sub in ("assets", "assets/Scenes"):
        d = os.path.join(R.PROJECT, sub)
        for f in sorted(os.listdir(d)):
            path = os.path.join(d, f)
            if os.path.isfile(path) and f not in SHOT_ONLY:
                h.update(f.encode())
                with open(path, "rb") as fh:
                    h.update(fh.read())
    with open(R.RUNTIME, "rb") as fh:
        h.update(hashlib.sha1(fh.read()).digest())
    return h.hexdigest()[:16]


def load_cache(root):
    meta = os.path.join(root, "bakes.json")
    if not os.path.exists(meta):
        return None
    with open(meta) as f:
        data = json.load(f)
    out = {}
    for k, lines in data.items():
        out[k] = Bake(k, os.path.join(root, k), lines)
    return out


def bake_all(work_root, cache_root=None):
    if cache_root:
        root = os.path.join(cache_root, bake_key())
        hit = load_cache(root)
        if hit:
            return hit, True
        work_root = root
        os.makedirs(cache_root, exist_ok=True)
        for old in os.listdir(cache_root):
            shutil.rmtree(os.path.join(cache_root, old), ignore_errors=True)
        os.makedirs(root)
    early = autoplay(work_root, "early", EARLY_T)
    half = until(work_root, "half", early, lambda b: b.pct() >= HALF_PCT, CHUNK)
    end = until(work_root, "end", half, lambda b: b.done is not None, END_CHUNK)
    out = {"early": early, "half": half, "end": end}
    keep = set(out)
    for d in os.listdir(work_root):
        if d not in keep and os.path.isdir(os.path.join(work_root, d)):
            shutil.rmtree(os.path.join(work_root, d), ignore_errors=True)
    with open(os.path.join(work_root, "bakes.json"), "w") as f:
        json.dump({k: v.lines for k, v in out.items()}, f)
    return out, False

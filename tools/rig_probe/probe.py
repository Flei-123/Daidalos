#!/usr/bin/env python3
"""Rigs the foreign models of models.json, walks them and puts numbers and pictures on the result.

    tools/rig_probe/probe.py WORKDIR [build/dai]      (downloads stay in WORKDIR, out of git)
"""
import json
import os
import subprocess
import sys
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tests"))

from glb_skinning import stretch  # noqa: E402
from glb_strip_skin import strip  # noqa: E402


def dai(binary, command, **args):
    words = ["%s=%s" % (k, v if isinstance(v, str) else json.dumps(v)) for k, v in args.items()]
    run = subprocess.run([binary, command] + words, capture_output=True, text=True, cwd=ROOT)
    return json.loads(run.stdout.strip().splitlines()[-1])


def fetch(url, path):
    if os.path.exists(path):
        return
    request = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(request, timeout=60) as answer, open(path, "wb") as handle:
        handle.write(answer.read())


def probe(entry, work, binary):
    source, bare, rigged = (os.path.join(work, entry["name"] + suffix) for suffix in (".source.glb", ".bare.glb", ".rigged.glb"))
    fetch(entry["file"], source)
    strip(source, bare)
    answer = dai(binary, "model.rig", model=bare, out=rigged)
    if not answer["ok"]:
        return {"error": answer}
    kind = answer["data"]["kind"]
    walked = dai(binary, "motion.apply", model=rigged, clips=["walk"], out=rigged)
    if not walked["ok"]:
        return {"kind": kind, "error": walked}
    for view, yaw in (("side", 90), ("front", 30)):
        dai(binary, "model.render", model=rigged, clip="walk", frames=6, columns=6, width=320, height=320,
            views=[[yaw, 10]], out=os.path.join(work, "%s.%s.png" % (entry["name"], view)))
    return {"kind": kind, "slide_cm": walked["data"]["clips"][0]["quality"]["foot_slide_cm"],
            **stretch(rigged, "walk")}


def main():
    work = os.path.abspath(sys.argv[1])
    binary = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "build", "dai"))
    os.makedirs(work, exist_ok=True)
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "models.json")) as handle:
        for entry in json.load(handle):
            print(entry["name"], json.dumps(probe(entry, work, binary)))


if __name__ == "__main__":
    main()

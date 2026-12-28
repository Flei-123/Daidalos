#!/usr/bin/env python3
"""A monitor showing animated app windows: the scene for roadmap "animate app windows and UIs".

    examples/app_windows/build.py OUT        DAI_BIN=... another build of `dai`
"""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DAI = os.environ.get("DAI_BIN", os.path.join(HERE, "..", "..", "build", "dai"))
SCENE = "scenes/desk.daidalos"


def start():
    return subprocess.Popen([DAI, "serve"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)


def call(dai, command, **args):
    dai.stdin.write(json.dumps({"cmd": command, "args": args}) + "\n")
    dai.stdin.flush()
    answer = json.loads(dai.stdout.readline())
    if not answer["ok"]:
        sys.exit("%s: %s" % (command, answer.get("error")))


def main(out):
    project = os.path.abspath(out)
    dai = start()
    call(dai, "project.create", path=project)
    scene = dict(project=project, scene=SCENE)
    call(dai, "scene.create", **scene)
    call(dai, "scene.add", name="Camera", kind="camera", position=[0, 1.1, 3.1], look_at=[0, 1.05, 0], **scene)
    call(dai, "scene.add", name="Lamp", kind="light", position=[1.5, 2.5, 2], intensity=12, range=12, **scene)
    call(dai, "scene.add", name="Desk", size=[4, 0.1, 1.6], position=[0, 0, 0], motion="static", color=[0.25, 0.16, 0.1], **scene)
    call(dai, "scene.add", name="Monitor", size=[3.2, 1.8, 0.08], position=[0, 1.05, 0], motion="static",
         props={"screen.enabled": 1, "screen.width": 1280, "screen.height": 720,
                "screen.background": [0.09, 0.14, 0.24]}, **scene)
    os.makedirs(os.path.join(project, "assets"), exist_ok=True)
    for name in ("desktop.js", "ui.fss"):
        shutil.copy(os.path.join(HERE, name), os.path.join(project, "assets", name))
    call(dai, "scene.set", node="Desk", props={"script": "desktop.js"}, **scene)
    dai.stdin.close()
    dai.wait()
    print(project)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "project"))

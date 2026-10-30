#!/usr/bin/env python3
import argparse
import json
import os
import socket
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from daibridge import Bridge, read_sources

PLAN = "projects/OddJobs/assets/oj_tower_plan.js"
BUILDER = "examples/scripts/oddjobs_eiffel.js"
PROJECT = "projects/OddJobs"
OUTPUTS = ["projects/OddJobs/scenes/eiffel.daiscene", "projects/OddJobs/assets/Scenes/eiffel.daidalos"]
NODE_LIMIT = 3400
VIEWS = [
    ("front", [0, 30, 72], [0, 36, 0], 62),
    ("diag", [52, 22, 52], [0, 34, 0], 62),
    ("base", [0, 1.75, 36], [0, 22, 0], 70),
    ("site", [0, 9, 58], [0, 6, 18], 60),
]


def wait_for_port(port, proc, seconds=60.0):
    deadline = time.time() + seconds
    while time.time() < deadline:
        if proc.poll() is not None:
            return False
        try:
            s = socket.create_connection(("127.0.0.1", port), 0.5)
            s.close()
            return True
        except (socket.error, OSError):
            time.sleep(0.2)
    return False


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def build(port, preview):
    env = dict(os.environ)
    env.setdefault("DAI_SHADER_DIR", "shaders")
    env["DAI_BRIDGE_PORT"] = str(port)
    host = subprocess.Popen(["build/modeling_shot", "/tmp", "1280", "720", "--project", PROJECT,
                             "--serve", "600", "--bridge", str(port)],
                            env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try:
        if not wait_for_port(port, host):
            print("error: the host never opened the bridge")
            return 1
        b = Bridge(port, timeout=600.0)
        answer = b.js(read_sources([PLAN, BUILDER]))
        if not answer.get("ok"):
            print("error: the builder failed: %r" % answer.get("error"))
            return 1
        info = json.loads(answer["result"])
        print("girders=%d bolts=%d nodes=%d validate_errors=%d"
              % (info["girders"], info["bolts"], info["nodes"], len(info["errors"])))
        for e in info["errors"]:
            print("  plan error: %s" % e)
        if info["errors"]:
            return 1
        if info["nodes"] > NODE_LIMIT:
            print("error: %d nodes above the budget of %d" % (info["nodes"], NODE_LIMIT))
            return 1
        for out in OUTPUTS:
            os.makedirs(os.path.dirname(out), exist_ok=True)
            saved = b.save(os.path.abspath(out))
            if not saved.get("ok"):
                print("error: could not save %s: %r" % (out, saved.get("error")))
                return 1
            print("saved %s" % out)
        if preview:
            os.makedirs(preview, exist_ok=True)
            for name, eye, target, fov in VIEWS:
                path = os.path.abspath(os.path.join(preview, "oj_preview_%s.png" % name))
                shot = b.shot(path, eye, target, fov)
                print("preview %s %s" % (path, "ok" if shot.get("ok") else shot.get("error")))
        b.quit()
        b.close()
        return 0
    finally:
        try:
            host.wait(timeout=20)
        except subprocess.TimeoutExpired:
            host.kill()
            host.wait()


def main():
    ap = argparse.ArgumentParser(description="build the ODD JOBS Eiffel Tower scene over the bridge")
    ap.add_argument("--port", type=int, default=0)
    ap.add_argument("--preview", nargs="?", const="/tmp", default=None,
                    help="also write bridge shots of the silhouette into this directory")
    args = ap.parse_args()
    os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    if not os.path.exists("build/modeling_shot"):
        print("error: build/modeling_shot missing - run tools/build_modeling_shot.sh")
        return 1
    rc = build(args.port or free_port(), args.preview)
    print("ok" if rc == 0 else "failed")
    return rc


if __name__ == "__main__":
    sys.exit(main())

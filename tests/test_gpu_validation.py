#!/usr/bin/env python3
"""The software driver on a test machine swallows what takes a real card down, so
a picture that looks right proves nothing. This draws a scene with a live screen,
shadows, particles, bending glass and slime under the Vulkan validation layer and fails on any report.

    python3 tests/test_gpu_validation.py [path/to/dai]      prints "N passed, M failed"
"""
import json
import os
import subprocess
import sys
import tempfile

from agent_screens import build

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DAI = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "dai"))
LAYER = "/usr/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json"
GLASS = """daidalos-material 1
transparency 0.9
roughness 0.4
thickness 0.02
drops 0.5
"""
REPORTS = ("VUID-", "UNASSIGNED-", "Validation Error")


class Script:
    """Collects the commands: the layer prints between the answers, so they are
    sent in one go and the whole output is read at the end."""

    def __init__(self):
        self.lines = []

    def ok(self, cmd, **args):
        self.lines.append(json.dumps({"cmd": cmd, "args": args}))


def add_glass(script, project, scene):
    """Two panes behind each other: the near one needs a picture that shows the far one."""
    materials = os.path.join(project, "assets", "materials")
    os.makedirs(materials)
    with open(os.path.join(materials, "frosted.daimat"), "w") as f:
        f.write(GLASS)
    for name, z in (("Near", 3), ("Far", 2)):
        script.ok("scene.add", name=name, size=[0.6, 0.6, 0.02], position=[0.5, 1, z], motion="static",
                  props={"material": "materials/frosted.daimat"}, **scene)
    script.ok("scene.add", name="Mass", kind="slime", size=[0.4, 1, 0], position=[-1.2, 0, 1.5], **scene)


def commands(tmp):
    project = os.path.join(tmp, "Validation")
    scene = dict(project=project, scene="scenes/tv.daidalos")
    script = Script()
    build(script, project, scene)
    script.ok("scene.add", name="Fire", kind="fire", size=[0.8, 0, 0.8], position=[0, 0.05, 1], **scene)
    add_glass(script, project, scene)
    view = dict(eye=[0, 1, 5], target=[0, 1, 0], width=320, height=180, effects="quality=high")
    script.ok("render.shot", out=os.path.join(tmp, "shot.png"), **view, **scene)
    script.ok("perf", ticks=8, width=320, height=180, effects="quality=high", **scene)
    return script.lines


def validated(lines):
    environment = dict(os.environ, VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation")
    run = subprocess.run([DAI, "serve"], input="\n".join(lines) + "\n", env=environment, text=True,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)
    return run.returncode, run.stdout.splitlines()


def main():
    if not os.path.exists(LAYER):
        print("skipped: vulkan-validationlayers is not installed")
        print("0 passed, 0 failed")
        return 0
    with tempfile.TemporaryDirectory() as tmp:
        lines = commands(tmp)
        code, output = validated(lines)
    answers = [json.loads(line) for line in output if line.startswith('{"')]
    reports = [line for line in output if any(mark in line for mark in REPORTS)]
    checks = [(code == 0, "dai serve exits cleanly: %d" % code),
              (len(answers) == len(lines) and all(a["ok"] for a in answers),
               "every command answers: %d of %d, %s" % (len(answers), len(lines), [a.get("error") for a in answers if not a["ok"]])),
              ('"glass"' in "".join(output), "bending glass was drawn"),
              (not reports, "the validation layer has nothing to report: %d lines, first:\n%s" % (len(reports), "\n".join(reports[:3])[:1500]))]
    failed = [what for ok, what in checks if not ok]
    for what in failed:
        print("  FAIL " + what)
    print("%d passed, %d failed" % (len(checks) - len(failed), len(failed)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

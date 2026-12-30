#!/usr/bin/env python3
"""Builds the tentacle pit: one arm that reaches for a drifting orb, winds round a post,
lets go and draws back, and seven more that idle around it.

    examples/tentacle_pit/build.py          DAI_BIN=... for another build of `dai`

Everything it writes lies in examples/tentacle_pit/project/.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
from project_builder import ProjectBuilder  # noqa: E402

PROJECT, SCENE = os.path.join(HERE, "project"), "scenes/pit.daidalos"
NEIGHBOURS = 7
POST = [1.0, 1.1, 0.0]


def surroundings(pit):
    pit.add("World", kind="empty", props={"environment": "sky=0.02,0.03,0.05 ambient=0.32 exposure=1.0 "
                                          "shadow_extent=12 fog=0.02 fog_color=0.05,0.08,0.11"})
    pit.add("Floor", position=[0, -0.5, 0], size=[24, 1, 24], motion="static", color=[0.11, 0.13, 0.14])
    pit.add("Back", position=[0, 2, -5.5], size=[24, 4, 1], motion="static", color=[0.09, 0.11, 0.13])
    pit.add("Post", kind="cylinder", position=POST, size=[0.3, 2.2, 0.3], motion="static", color=[0.55, 0.42, 0.2])
    pit.add("Sun", kind="light", light="sun", look_at=[0.5, 0.8, 0.6], intensity=1.6)
    pit.add("Lamp", kind="light", position=[2.6, 2.6, 2.2], intensity=12, color=[1.0, 0.72, 0.45])


def arms(pit):
    pit.add("Arm", position=[0, 0, 0], motion="static", props={"node.asset": "models/tentacle.glb", "collider.enabled": 0})
    for i in range(NEIGHBOURS):
        angle = math.pi * (0.95 + 1.1 * i / (NEIGHBOURS - 1))
        far = 3.1 + 0.6 * (i % 2)
        pit.add("Idle%d" % i, position=[far * math.cos(angle), 0, far * math.sin(angle)], motion="static",
                size=[0.85] * 3, props={"node.asset": "models/tentacle.glb", "collider.enabled": 0})


def build():
    pit = ProjectBuilder(PROJECT, SCENE)
    pit.models(["tentacle"])
    surroundings(pit)
    arms(pit)
    pit.add("Orb", kind="sphere", position=[-1.1, 1.4, 0.8], size=[0.24] * 3, motion="kinematic",
            color=[0.2, 0.9, 0.75])
    pit.add("Camera", kind="camera", position=[0.3, 2.2, 4.6], look_at=[0.2, 1.0, 0], tag="MainCamera",
            props={"camera.fov": 52})
    for name, script in [("Arm", "show.js"), ("Orb", "orb.js")] + [("Idle%d" % i, "idle.js") for i in range(NEIGHBOURS)]:
        with open(os.path.join(HERE, "scripts", script)) as source:
            pit.order("script.write", project=pit.project, scene=pit.scene, path=script, source=source.read(),
                      attach=name)
    pit.starts_here("Tentacle Pit")
    pit.stop()


if __name__ == "__main__":
    build()
    print("built", PROJECT)

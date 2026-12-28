#!/usr/bin/env python3
"""Builds a room of an oil rig: a thick glass riser that black slime creeps up in, the tank it
fills, and a wall with signs, rust and blood.

    examples/rig_materials/build.py          DAI_BIN=... for another build of `dai`

Everything it writes lies in examples/rig_materials/project/. Nothing comes from outside.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import parts  # noqa: E402
from project_builder import ProjectBuilder  # noqa: E402

PROJECT = os.path.join(HERE, "project")
RISER, TANK, PANE = [-1.35, 0, 0], [1.75, 0, -0.75], [0.35, 0, 1.15]


class Room(ProjectBuilder):
    def build_models(self):
        """Models stay from one build to the next while their recipe does."""
        recipes = os.path.join(HERE, "project", "recipes")
        os.makedirs(recipes, exist_ok=True)
        for name, recipe in parts.recipes().items():
            path, text = os.path.join(recipes, name + ".json"), json.dumps(recipe, indent=1)
            model = os.path.join(self.folder("models"), name + ".glb")
            if os.path.exists(model) and os.path.exists(path) and open(path).read() == text:
                continue
            with open(path, "w") as f:
                f.write(text)
            self.order("model.build", recipe=path, out=model)

    def model(self, name, at, rotation=(0, 0, 0), **more):
        self.add(name.capitalize(), kind="empty", position=at, rotation=list(rotation),
                 props={"node.asset": "models/%s.glb" % name, "renderer.enabled": 1, **more})

    def behave(self, node, script):
        with open(os.path.join(HERE, "scripts", script)) as source:
            self.order("script.write", project=self.project, scene=self.scene, path=script,
                       source=source.read(), attach=node)

    def lamp(self, name, at, target, intensity, color, size=(0.9, 0.25)):
        self.add(name, kind="light", light="area", position=at, look_at=target, intensity=intensity, range=9,
                 size=[size[0], size[1], 0], color=color)


def build():
    room = Room(PROJECT, "scenes/rig.daidalos")
    room.build_models()
    room.add("World", kind="empty", props={"environment": "sky=0.10,0.13,0.15 ground=0.05,0.05,0.045 ambient=0.35 exposure=1.25 fog=0 fog_color=0,0,0"})
    for name in ("floor", "wall"):
        room.model(name, [0, 0, 0])
    room.model("riser", RISER)
    room.model("tank", TANK)
    room.model("pane", PANE, **{"glass.cracks": 0.55, "glass.drops": 0.7})
    room.add("Crude", kind="slime", size=[parts.BORE * 2, parts.RISER_HEIGHT, 0], position=RISER,
             props={"slime.level": 0.72, "slime.bubbles": 0.6, "slime.strands": 0.8})
    room.add("Fill", kind="slime", size=[parts.GAUGE_BORE * 2, parts.GAUGE_HEIGHT, 0],
             position=[TANK[0] + parts.GAUGE[0], parts.GAUGE[1], TANK[2] + parts.GAUGE[2]], props={"slime.level": 0.3})
    room.add("Leak", kind="slime", size=[0.7, 1.5, 0.05], position=[0.32, 0.75, parts.WALL_Z + 0.002],
             props={"slime.shape": "wall", "slime.level": 0.8, "slime.speed": 0.01, "slime.fall": 0.75})
    room.lamp("Key", [-2.6, 3.3, 2.6], [-0.9, 1.2, -0.4], 13, [1.0, 0.86, 0.68])
    room.lamp("Fill light", [3.2, 2.9, 2.4], [1.2, 1.0, -0.8], 8, [0.62, 0.80, 1.0])
    room.lamp("Behind", [-1.5, 2.9, -1.35], [-1.35, 0.8, 0.3], 6, [0.75, 1.0, 0.85], (0.7, 0.2))
    room.add("Camera", kind="camera", position=[0.1, 1.55, 4.3], look_at=[0.1, 1.35, -0.6], tag="MainCamera")
    room.behave("World", "pump.js")
    room.stop()


if __name__ == "__main__":
    build()
    print("built", PROJECT)

#!/usr/bin/env python3
"""Builds a pump room: a thick glass column that black slime creeps up in, the tank it
fills, a gauge with clear oil, and a wall with signs, rust and blood.

    examples/pump_room/build.py          DAI_BIN=... for another build of `dai`

Everything it writes lies in examples/pump_room/project/. Nothing comes from outside.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import marks  # noqa: E402
import parts  # noqa: E402
from project_builder import ProjectBuilder  # noqa: E402

PROJECT = os.path.join(HERE, "project")
COLUMN, TANK, PANE = [-1.35, 0, 0], [1.75, 0, -0.75], [0.35, 0, 1.15]


OIL = {"slime.color": [0.55, 0.25, 0.03], "slime.roughness": 0.05, "slime.thickness": 0, "slime.transparency": 0.9,
       "slime.strands": 0, "slime.bubbles": 0.15}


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


def lay_marks(room):
    wall = parts.WALL_Z
    marks.build(room)
    marks.lay(room, "Danger", "danger", [-0.56, 1.95, wall], [0.72, 0.72])
    marks.lay(room, "Number", "number", [-2.9, 1.95, wall], [0.75, 0.75], opacity=0.85)
    marks.lay(room, "Splash", "blood", [-0.48, 1.0, wall], [0.95, 0.95])
    marks.lay(room, "Washed", "rust_run", [-2.75, 1.22, wall], [0.9, 0.8])
    marks.lay(room, "Spill", "slime_streak", [0.55, 2.3, wall], [0.8, 0.95])
    marks.lay(room, "Grime", "grime", [1.7, 0, 0.5], [2.2, 1.4], (-90, 0, 0), 0.8)
    marks.lay(room, "Crack", "crack", [0.75, 0, 1.9], [1.1, 1.1], (-90, 25, 0))
    turn = math.radians(-22)
    marks.lay(room, "Warning", "warning", [TANK[0] + 0.92 * math.sin(turn), 1.95, TANK[2] + 0.92 * math.cos(turn)],
              [0.42, 0.42], (0, -22, 0), depth=0.16)
    for i in range(7):
        side = 1 if i % 2 else -1
        marks.lay(room, "Step%d" % i, "footprint", [-0.42 + 0.1 * side + 0.05 * i, 0, 2.7 - 0.55 * i], [0.13 * side, 0.32],
                  (-90, -5, 0), 1 - 0.08 * (6 - i))


def build():
    room = Room(PROJECT, "scenes/room.daidalos")
    room.build_models()
    room.add("World", kind="empty", props={"environment": "sky=0.10,0.13,0.15 ground=0.05,0.05,0.045 ambient=0.35 exposure=1.25 fog=0 fog_color=0,0,0"})
    for name in ("floor", "wall"):
        room.model(name, [0, 0, 0])
    room.model("column", COLUMN)
    room.model("tank", TANK)
    room.model("pane", PANE, **{"glass.cracks": 0.55, "glass.drops": 0.7})
    room.add("Mass", kind="slime", size=[parts.BORE * 2, parts.COLUMN_HEIGHT, 0], position=COLUMN,
             props={"slime.level": 0.72, "slime.bubbles": 0.6, "slime.strands": 0.8})
    room.add("Fill", kind="slime", size=[parts.GAUGE_BORE * 2, parts.GAUGE_HEIGHT, 0],
             position=[TANK[0] + parts.GAUGE[0], parts.GAUGE[1], TANK[2] + parts.GAUGE[2]], props={"slime.level": 0.55, **OIL})
    room.add("Leak", kind="slime", size=[0.7, 1.5, 0.05], position=[0.32, 0.75, parts.WALL_Z + 0.002],
             props={"slime.shape": "wall", "slime.level": 0.8, "slime.speed": 0.01, "slime.fall": 0.75})
    lay_marks(room)
    room.lamp("Key", [-2.6, 3.3, 2.6], [-0.9, 1.2, -0.4], 13, [1.0, 0.86, 0.68])
    room.lamp("Fill light", [3.2, 2.9, 2.4], [1.2, 1.0, -0.8], 8, [0.62, 0.80, 1.0])
    room.lamp("Behind", [-1.5, 2.9, -1.35], [-1.35, 0.8, 0.3], 6, [0.75, 1.0, 0.85], (0.7, 0.2))
    room.add("Camera", kind="camera", position=[0.1, 1.55, 4.3], look_at=[0.1, 1.35, -0.6], tag="MainCamera")
    room.behave("World", "pump.js")
    room.stop()


if __name__ == "__main__":
    build()
    print("built", PROJECT)

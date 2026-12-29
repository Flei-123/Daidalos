#!/usr/bin/env python3
"""Builds everything the 20 s film "Night watch" is shot in: a museum hall, a guard, a statue that turns its head.

    examples/museum_night/build.py

Everything it writes lies in examples/museum_night/project/; the voices are recorded after it (README.md)."""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
EXAMPLES = os.path.dirname(HERE)
sys.path[:0] = [os.path.join(EXAMPLES, "..", "tools"), os.path.join(EXAMPLES, "whistle_peak")]
import recordings  # noqa: E402
from project_builder import ProjectBuilder  # noqa: E402
from recordings import clip, layer  # noqa: E402

PROJECT = os.path.join(HERE, "project")
SCENE = "scenes/hall.daidalos"
STONE = [0.34, 0.33, 0.31]
WALL = [0.13, 0.15, 0.17]
FLOOR = [0.11, 0.09, 0.08]
CLOCK, STEPS, SCRAPE = 417593, 406678, 392055


def box(stage, name, size, position, color, **more):
    stage.add(name, size=size, position=position, color=color, motion="static", **more)


def build_hall(stage):
    box(stage, "Floor", [18, 0.2, 14], [0, -0.1, 0], FLOOR)
    box(stage, "Back wall", [18, 9, 0.3], [0, 4.5, -6], WALL)
    box(stage, "Front wall", [18, 9, 0.3], [0, 4.5, 7], WALL)
    box(stage, "Left wall", [0.3, 9, 14], [-9, 4.5, 0], WALL)
    box(stage, "Right wall", [0.3, 9, 14], [9, 4.5, 0], WALL)
    for i, x in enumerate((-6, -3, 3, 6)):
        stage.add("Column %d" % i, kind="cylinder", size=[0.6, 5, 0.6], position=[x, 2.5, -4.6], color=STONE, motion="static")
        box(stage, "Base %d" % i, [0.85, 0.25, 0.85], [x, 0.125, -4.6], STONE)
        box(stage, "Capital %d" % i, [0.85, 0.2, 0.85], [x, 5.1, -4.6], STONE)
    for i, x in enumerate((-4.5, 4.5, 0)):
        box(stage, "Frame %d" % i, [1.7, 2.1, 0.08], [x, 2.6, -5.82], [0.35, 0.24, 0.08])
        box(stage, "Canvas %d" % i, [1.45, 1.85, 0.1], [x, 2.6, -5.8], [0.05, 0.07, 0.1])
    box(stage, "Plinth", [1.1, 0.9, 1.1], [0, 0.45, -3], STONE)
    box(stage, "Plinth top", [1.25, 0.1, 1.25], [0, 0.95, -3], STONE)


def build_figures(stage):
    stage.models([os.path.join(HERE, name) for name in ("guard", "statue")])
    stage.add("Statue", kind="empty", position=[0, 1.0, -3], props={"node.asset": "models/statue.glb", "renderer.enabled": 1})
    stage.add("Guard", kind="empty", position=[-4.6, 0, 0.9], rotation=[0, 125, 0],
              props={"node.asset": "models/guard.glb", "renderer.enabled": 1})


def build_light(stage):
    stage.add("Moon", kind="light", light="area", position=[-5, 8, 6.5], look_at=[0, 0.5, -2.5], size=[3, 2.5, 0],
              intensity=5, range=18, props={"light.color": [0.5, 0.65, 1.0]})
    stage.add("Spot", kind="light", light="spot", position=[0.6, 4.8, -1.4], look_at=[0, 1.9, -3], intensity=9, range=9,
              props={"light.color": [1.0, 0.86, 0.66], "light.shadow": 1})
    stage.add("Fill", kind="light", light="point", position=[2.5, 2.4, 2.5], intensity=2, range=10,
              props={"light.color": [0.55, 0.6, 0.8]})
    stage.add("Torch", kind="light", light="point", position=[-4.3, 1.3, 1.4], intensity=2.5, range=4,
              props={"light.color": [1.0, 0.74, 0.45]})
    stage.add("Surroundings", kind="empty", props={"environment": "sky=0.02,0.03,0.06 ground=0.01,0.01,0.015 ambient=0.35 exposure=0.75",
                                                   "renderer.enabled": 0})


def build_sounds(stage):
    recordings.build(stage, "clock", 20, [layer(clip(stage, CLOCK), length=20, gain=-4, fade=(0.5, 1.0))], 0.45, -18)
    recordings.build(stage, "steps", 4.2, [layer(clip(stage, STEPS), start=0.5, length=4.2, fade=(0.05, 0.4))], 0.5, -9)
    recordings.build(stage, "scrape", 2.4, [layer(clip(stage, SCRAPE), start=0.2, length=2.4, freq=0.55, fade=(0.1, 0.8),
                                                  filter="lowpass", cutoff=2500)], 0.5, -10)


def main():
    stage = ProjectBuilder(PROJECT, SCENE)
    stage.folder("fonts")
    shutil.copy(os.path.join(EXAMPLES, "models", "fonts", "InterDisplay-Medium.ttf"), stage.folder("fonts"))
    build_hall(stage)
    build_figures(stage)
    build_light(stage)
    build_sounds(stage)
    os.makedirs(os.path.join(PROJECT, "music"), exist_ok=True)
    with open(os.path.join(HERE, "museum_night.score")) as score:
        stage.order("music.build", project=PROJECT, text=score.read(), out=os.path.join(PROJECT, "music", "museum_night.wav"))
    shutil.copy(os.path.join(HERE, "museum_night.film"), PROJECT)
    stage.engine.stop()
    print("built", PROJECT)


if __name__ == "__main__":
    main()

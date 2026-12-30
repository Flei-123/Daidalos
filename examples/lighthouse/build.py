#!/usr/bin/env python3
"""Builds everything the film "Lighthouses" is shot in: a tower on a rock in the night sea, its lens, a ship.

    examples/lighthouse/build.py

Everything it writes lies in examples/lighthouse/project/; the narration is recorded after it (README.md)."""
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
EXAMPLES = os.path.dirname(HERE)
sys.path[:0] = [os.path.join(EXAMPLES, "..", "tools"), HERE]
import models  # noqa: E402
from project_builder import ProjectBuilder  # noqa: E402

PROJECT = os.path.join(HERE, "project")
SCENE = "scenes/coast.daidalos"
NIGHT = ("sky=0.022,0.032,0.055 ground=0.008,0.010,0.014 ambient=0.9 exposure=1.15 fog=0.0035 "
         "fog_color=0.014,0.022,0.036 shadow_extent=90")
HORIZON = "0:0.055,0.060,0.080;0.1:0.032,0.042,0.065;0.4:0.012,0.018,0.034;1:0.004,0.008,0.018"
MOON = [0.55, 0.42, 0.72]
WARM = [1.0, 0.80, 0.50]
LAMP_HEIGHT = models.GALLERY + 2.3
BEAM_START = 3.5
# name, colour, emission
GLOWS = (("flame", WARM, 30), ("window", [1.0, 0.62, 0.28], 5), ("white_light", [0.9, 0.95, 1.0], 18),
         ("red_light", [1.0, 0.05, 0.03], 14), ("green_light", [0.05, 1.0, 0.25], 14))
# place relative to the ship's origin, size, glow
SHIP_LIGHTS = [([-9 + x, 5.8, 3.05], [0.7, 0.6, 0.1], "window") for x in (-3, -1.5, 0, 1.5, 3)] + [
    ([-9, 8.8, 3.55], [3.8, 0.7, 0.1], "window"), ([10, 12.7, 0], [0.45, 0.45, 0.45], "white_light"),
    ([-9, 10.0, 3.3], [0.4, 0.4, 0.4], "green_light"), ([-22, 5.0, 0], [0.4, 0.4, 0.4], "red_light")]
SOUNDS = ("sea", "wind")


def build_models(stage):
    folder = stage.folder("models")
    for make in models.ALL:
        recipe = make()
        source = os.path.join(folder, recipe["name"] + ".json")
        text = json.dumps(recipe, indent=1)
        out = os.path.join(folder, recipe["name"] + ".glb")
        if os.path.exists(out) and os.path.exists(source) and open(source).read() == text:
            continue
        with open(source, "w") as f:
            f.write(text)
        stage.order("model.build", recipe=source, out=out)


def build_materials(stage):
    folder = stage.folder("materials")
    for name, color, emission in GLOWS:
        with open(os.path.join(folder, name + ".daimat"), "w") as f:
            f.write("daidalos-material 1\ncolor %g %g %g\nemissive_color %g %g %g\nemissive %g\n" % (*color, *color, emission))


def model(stage, name, asset, position, **more):
    stage.add(name, kind="empty", position=position, props={"node.asset": "models/%s.glb" % asset, "renderer.enabled": 1}, **more)


def glow(stage, name, size, position, material, **more):
    stage.add(name, size=size, position=position, motion="static", props={"material": "materials/%s.daimat" % material}, **more)


def build_surroundings(stage):
    stage.add("Surroundings", kind="empty", props={"environment": NIGHT})
    stage.add("Moon", kind="light", light="sun", look_at=MOON, intensity=0.8, props={"light.color": [0.60, 0.72, 1.0]})
    stage.add("Sky", kind="sky", props={
        "sky.sunward": HORIZON, "sky.toward": MOON, "sky.clouds": 0.45, "sky.heaps": 0.2,
        "sky.cloudLow": [0.030, 0.036, 0.050], "sky.cloudLowUp": 0.1, "sky.cloudHigh": [0.046, 0.058, 0.082],
        "sky.cloudHighUp": 0.6, "sky.cloudDrift": [0.004, 0, 0.005], "sky.stars": 0.8, "sky.starsUp": 0.12})
    stage.add("Sea", kind="water", position=[0, 0, 0], size=[16000, 0, 16000], props={
        "water.color": [0.006, 0.022, 0.028], "water.deepColor": [0.002, 0.009, 0.015], "water.waveStrength": 0.5,
        "water.waveSize": 2.2, "water.flow": [0.5, 0, 0.6], "water.seaHeight": 1.6, "water.seaLength": 34})


def build_coast(stage):
    model(stage, "Rock", "rock", [0, 0, 0])
    model(stage, "Tower", "tower", [0, models.TOWER_BASE, 0])
    model(stage, "Lantern", "lantern", [0, models.GALLERY, 0])
    model(stage, "House", "house", [-7.5, models.TOWER_BASE - 0.2, 2.0], rotation=[0, 20, 0])
    model(stage, "Lens frame", "lens_frame", [0, LAMP_HEIGHT, 0])
    model(stage, "Lens", "lens_glass", [0, LAMP_HEIGHT, 0])
    glow(stage, "Flame", [0.26, 0.55, 0.26], [0, LAMP_HEIGHT, 0], "flame", kind="capsule")
    glow(stage, "House window", [1.1, 0.9, 0.12], [-7.5 + 0.73, models.TOWER_BASE + 1.5, 2.0 + 2.01], "window",
         rotation=[0, 20, 0])


def build_lamps(stage):
    stage.add("Lamp", kind="light", light="point", position=[0, LAMP_HEIGHT, 0], intensity=8, range=22,
              props={"light.color": WARM})
    # The beams start just outside the glazing: a spot inside the flame is shadowed by it.
    stage.add("Rotor", kind="empty", position=[0, LAMP_HEIGHT, 0])
    for name, yaw, side in (("BeamA", 0, -1), ("BeamB", 180, 1)):
        stage.add(name, kind="light", light="spot", parent="Rotor", position=[0, 0, side * BEAM_START], rotation=[-4, yaw, 0],
                  intensity=2600, range=320, props={"light.color": WARM, "light.cone": 9})


def build_ship(stage):
    model(stage, "Ship", "ship", [-48, -0.6, -30])
    for i, (place, size, material) in enumerate(SHIP_LIGHTS):
        glow(stage, "Ship light %d" % i, size, place, material, parent="Ship")


def build_sounds(stage):
    storm = os.path.join(EXAMPLES, "storm_sea", "sounds")
    for name in SOUNDS:
        stage.order("sound.build", project=PROJECT, name=name, recipe_file=os.path.join(storm, name + ".json"), variations=2)


def main():
    stage = ProjectBuilder(PROJECT, SCENE)
    stage.folder("fonts")
    shutil.copy(os.path.join(EXAMPLES, "models", "fonts", "InterDisplay-Medium.ttf"), stage.folder("fonts"))
    build_materials(stage)
    build_models(stage)
    build_surroundings(stage)
    build_coast(stage)
    build_lamps(stage)
    build_ship(stage)
    build_sounds(stage)
    os.makedirs(os.path.join(PROJECT, "music"), exist_ok=True)
    with open(os.path.join(HERE, "lighthouse.score")) as score:
        stage.order("music.build", project=PROJECT, text=score.read(), out=os.path.join(PROJECT, "music", "lighthouse.wav"))
    shutil.copy(os.path.join(HERE, "lighthouse.film"), PROJECT)
    stage.engine.stop()
    print("built", PROJECT)


if __name__ == "__main__":
    main()

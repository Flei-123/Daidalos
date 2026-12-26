#!/usr/bin/env python3
"""Builds a log cabin that burns at dusk in the snow, and an old television beside it
that shows the fire live out of a second camera.

    examples/fire_hut/build.py          DAI_BIN=... for another build of `dai`

Everything it writes lies in examples/fire_hut/project/.
"""
import json
import os
import shutil
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import cabin  # noqa: E402
import glass  # noqa: E402
from project_builder import RECIPES, ProjectBuilder  # noqa: E402
from terrain_png import write_heights, write_weights  # noqa: E402

PROJECT = os.path.join(HERE, "project")
TELEVISION = "library/polyhaven/Television_01/Television_01.glb"
SNOW = "library/ambientcg/Snow010A/Snow010A.daimat"
LAND, SAMPLES = 240.0, 961              # metres per side, heights per side
TREES = {"spruce_a": (18.0, 70), "spruce_b": (19.0, 70), "spruce_d": (7.0, 40), "spruce_e": (18.0, 60)}
CLEARING = 17.0                         # metres without trees around the cabin

DUSK = ("sky=0.045,0.075,0.16 ground=0.03,0.04,0.07 ambient=0.55 exposure=1.25 fog=0.0025 "
        "fog_color=0.030,0.042,0.085 ground_fog=0.0015 ground_fog_height=3 shadow_extent=45")
HORIZON = "0:0.36,0.155,0.095;0.05:0.25,0.13,0.115;0.12:0.105,0.085,0.14;0.25:0.04,0.055,0.13;0.6:0.014,0.026,0.075;1:0.009,0.017,0.052"
AWAY = "0:0.040,0.048,0.092;0.15:0.032,0.044,0.098;0.4:0.018,0.030,0.080;1:0.009,0.017,0.052"


def hills(x, z):
    """Nearly level around the cabin, a wooded rise behind it."""
    waves = (np.sin(x * 0.11 + 1.3) * np.sin(z * 0.093) * 0.35 + np.sin(x * 0.31 + z * 0.17) * 0.09
             + np.sin(x * 0.83 - z * 0.61 + 0.7) * 0.03)
    away = np.hypot(x, z)
    level = np.clip((away - 5.5) / 9, 0, 1)
    return waves * level + np.clip(away - 20, 0, None) ** 1.25 * 0.10


def melted(x, z):
    """Where the fire has taken the snow, 0..1."""
    beside = np.maximum(np.abs(x) - cabin.HALF_WIDTH, np.abs(z) - cabin.HALF_DEPTH)
    ragged = 0.35 * np.sin(x * 2.3 + 0.4) * np.sin(z * 1.9) + 0.2 * np.sin(x * 5.1 - z * 4.3)
    return np.clip((0.95 - beside + ragged) / 0.7, 0, 1)


def add_land(hut):
    folder = hut.folder("land")
    side = np.linspace(-LAND / 2, LAND / 2, SAMPLES)
    x, z = np.meshgrid(side, side)
    heights, wet = hills(x, z) - 0.07 * melted(x, z), melted(x, z)
    span = write_heights(os.path.join(folder, "heights.png"), heights)
    nothing = np.zeros_like(wet)
    write_weights(os.path.join(folder, "layers.png"), np.stack([1 - wet, wet, nothing, nothing], axis=-1))
    layers = SNOW + ";" + hut.grounds([("scorched", (0.035, 0.03, 0.028), 1.5, 0.45)])
    hut.add("Ground", kind="terrain",
            props=dict(span, **{"terrain.heights": "land/heights.png", "terrain.size": LAND, "terrain.layers": layers,
                                "terrain.weights": "land/layers.png", "terrain.detail": 60}))
    return folder


def add_forest(hut, folder):
    dice = np.random.default_rng(11)
    for name, (tall, count) in TREES.items():
        around, away = dice.uniform(0, 2 * np.pi, count), CLEARING + 75 * dice.random(count) ** 1.3
        x, z = away * np.cos(around), away * np.sin(around)
        behind = (z < 9) | (np.abs(x) > 14)     # the cameras stand in front
        rows = np.stack([x, hills(x, z) - 0.3, z, dice.uniform(0, 360, count), dice.uniform(0.55, 1.05, count),
                         dice.uniform(0.9, 1.2, count), *dice.normal(0, 1.5, (2, count))], axis=1)[behind]
        np.savetxt(os.path.join(folder, name + ".txt"), rows, "%.2f %.2f %.2f %.0f %.3f %.2f %.1f %.1f",
                   header="x y z yaw scale width lean_x lean_z")
        hut.add(name.capitalize(), kind="scatter",
                props={"node.asset": "models/%s_snow.glb" % name, "scatter.places": "land/%s.txt" % name, "scatter.tint": 0.25})


def build_model(hut, recipe):
    path = os.path.join(hut.folder("models"), recipe["name"] + ".json")
    with open(path, "w") as f:
        json.dump(recipe, f, indent=1)
    hut.order("model.build", recipe=path, out=path.replace(".json", ".glb"))


def add_cabin(hut):
    build_model(hut, cabin.recipe(os.path.relpath(os.path.join(RECIPES, "textures"), hut.folder("models"))))
    hut.add("Cabin", position=[0, -0.04, 0], props={"node.asset": "models/log_cabin.glb"})


def add_fire(hut):
    """One large fire under the open roof, and tongues out of window and door."""
    def off(*names):
        return {name: 0 for name in names}

    # many flames of a man's height, not a few as large as the cabin: their detail is that of flames
    hut.add("Fire", kind="fire", size=[2.8, 1.5, 2.6], position=[1.0, 2.5, 0],
            props={"emitter.rate": 42, "emitter.life": 1.0, "emitter.glow": 1.7, "emitter.sizeStart": 2.8, "emitter.sizeEnd": 2.1,
                   "emitter.speed": 1.8, "emitter.turbulence": 1.6, "emitter.seed": 3, **off("light.enabled")})
    # above the rafters, which would shine if it hung between them
    hut.add("Blaze", kind="light", light="point", position=[1.0, 4.9, 0.4], intensity=58, range=34,
            props={"light.color": [1, 0.35, 0.08], "light.flicker": 0.45, "light.shadow": 1})
    hut.add("Ridge", kind="fire", size=[1.4, 0.2, 1.0], position=[-0.6, 3.3, 0],
            props=dict(off("light.enabled"), **{"emitter.glow": 1.6, "emitter.rate": 14, "emitter.sizeStart": 1.6, "emitter.sizeEnd": 0.96}))
    hut.add("Window", kind="fire", size=[0.95, 0.2, 0.25], position=[1.1, 1.15, 2.15],
            props=dict(off("light.enabled"), **{"emitter.wind": [0, 0.3, 0.7], "emitter.seed": 5}))
    hut.add("Door", kind="fire", size=[0.8, 0.1, 0.5], position=[-1.25, 0.1, 1.5],
            props=dict(off("light.enabled"), **{"emitter.seed": 7}))
    hut.add("Beam", kind="fire", size=[0.35, 0.05, 0.3], position=[2.3, 0.35, 2.95],
            props={"emitter.seed": 9, "emitter.rate": 6, "emitter.sizeStart": 0.8, "light.intensity": 6, "light.range": 13,
                   "light.shadow": 0})      # nothing stands before it, and maps would triple what it costs
    wind = [0.9, 0.9, -0.35]
    hut.add("Smoke", kind="smoke", size=[2.6, 0.4, 2.0], position=[0.9, 4.6, 0],
            props={"emitter.wind": wind, "emitter.rate": 16, "emitter.life": 9, "emitter.warmup": 10, "emitter.turbulence": 1.1,
                   "emitter.sizeStart": 1.9, "emitter.sizeEnd": 6.5, "emitter.alphaStart": 0.97, "emitter.fadeIn": 0.06,
                   "emitter.colorStart": [0.025, 0.022, 0.02], "emitter.colorEnd": [0.06, 0.06, 0.065]})
    hut.add("Sparks", kind="sparks", size=[2.4, 0.5, 1.8], position=[1.0, 3.0, 0],
            props={"emitter.rate": 80, "emitter.wind": [0.9, 2.2, -0.35], "emitter.life": 2.6, "emitter.gravity": 0.25})


def add_television(hut):
    hut.library(os.path.join(HERE, "licences.json"))
    models = hut.folder("models")
    shutil.copy(os.path.join(PROJECT, "assets", TELEVISION), os.path.join(models, "television.glb"))
    shape = glass.cut_out(os.path.join(models, "television.glb"), os.path.join(models, "television_glass.glb"))
    height = 480
    build_model(hut, cabin.stump())
    hut.add("Stump", position=[-1.75, 0, 6.6], props={"node.asset": "models/stump.glb"})
    hut.add("Television", position=[-1.75, 0.44, 6.6], rotation=[0, 14, 0], props={"node.asset": "models/television.glb"})
    hut.add("Glass", parent="Television",
            props={"node.asset": "models/television_glass.glb", "screen.enabled": 1, "screen.material": "screen",
                   "screen.source": "SecondCamera", "screen.width": round(height * shape / 2) * 2, "screen.height": height,
                   "screen.fps": 25, "screen.tube": 1})
    # A screen throws no light, so this lamp is its glow on the snow.
    hut.add("Shimmer", kind="light", light="area", parent="Television", size=[0.36, 0.28, 0], position=[-0.06, 0.24, 0.20],
            rotation=[0, 180, 0], intensity=0.35, range=4, props={"light.color": [1, 0.62, 0.42], "light.flicker": 0.25})


def main():
    hut = ProjectBuilder(PROJECT, "scenes/hut.daidalos")
    hut.models(["trees/%s_snow" % name for name in TREES])
    hut.library(os.path.join(HERE, "licences.json"))
    hut.add("Surroundings", kind="empty", props={"environment": DUSK})
    hut.add("Dusk", kind="sky", props={"sky.sunward": HORIZON, "sky.away": AWAY, "sky.toward": [-0.6, 0, -1], "sky.clouds": 0.6,
                                       "sky.cloudLow": [0.30, 0.12, 0.09], "sky.cloudHigh": [0.05, 0.05, 0.10],
                                       "sky.stars": 0.5, "sky.starsUp": 0.3})
    hut.add("Afterglow", kind="light", light="sun", look_at=[-0.6, 0.35, -1], intensity=0.10, props={"light.color": [0.75, 0.72, 1.0]})
    add_forest(hut, add_land(hut))
    add_cabin(hut)
    add_fire(hut)
    add_television(hut)
    hut.add("Snowfall", kind="snow", size=[22, 6, 16], position=[0, 5, 6], props={"emitter.rate": 420, "emitter.collide": 0,
                   "emitter.sizeStart": 0.014, "emitter.sizeEnd": 0.014})
    hut.add("MainCamera", kind="camera", position=[1.9, 1.3, 13.4], look_at=[0.4, 3.1, 0], props={"camera.fov": 48})
    hut.add("SecondCamera", kind="camera", position=[7.2, 2.6, 6.4], look_at=[0.3, 1.9, 0], props={"camera.fov": 46})
    shutil.copy(os.path.join(HERE, "hut.film"), PROJECT)
    hut.stop()
    print("built", PROJECT)


if __name__ == "__main__":
    main()

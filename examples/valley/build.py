#!/usr/bin/env python3
"""Builds the valley: a real lake, its mountains and its forest as one scene.

    examples/valley/build.py DEM        the folder with the scan (README.md)
    DAI_BIN=...                         another build of `dai`

Everything it writes lies in examples/valley/project/.
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import convert  # noqa: E402
from project_builder import ProjectBuilder  # noqa: E402
from wood import LEAFY, SPRUCES  # noqa: E402

PROJECT = os.path.join(HERE, "project")
TREES = [*SPRUCES, *LEAFY]

# What the scan is too coarse for, by rule: young growth, reeds and high grass along the shore, dead wood.
SHORE = {
    "bush_a": {"scatter.density": 200, "scatter.slope": 45, "scatter.low": 0.7, "scatter.high": 11,
               "scatter.smallest": 0.3, "scatter.largest": 1.4},
    "bush_b": {"scatter.density": 240, "scatter.slope": 45, "scatter.low": 0.5, "scatter.high": 11,
               "scatter.smallest": 0.4, "scatter.largest": 1.5},
    "reed": {"scatter.density": 5000, "scatter.slope": 30, "scatter.low": 0.02, "scatter.high": 0.8,
             "scatter.smallest": 0.6, "scatter.largest": 1.1},
    "tall_grass": {"scatter.density": 5000, "scatter.slope": 40, "scatter.low": 0.2, "scatter.high": 4,
                   "scatter.smallest": 0.3, "scatter.largest": 0.8},
    "fallen_tree": {"scatter.density": 3, "scatter.slope": 20, "scatter.low": 0.6, "scatter.high": 60,
                    "scatter.smallest": 0.6, "scatter.largest": 1.1},
    "dead_tree": {"scatter.density": 0.7, "scatter.slope": 45, "scatter.low": 1, "scatter.high": 60,
                  "scatter.smallest": 0.8, "scatter.largest": 1.5},
    "stump": {"scatter.density": 12, "scatter.slope": 35, "scatter.low": 0.8, "scatter.high": 60,
              "scatter.smallest": 0.7, "scatter.largest": 1.4},
}

# The layers of the terrain: colour, metres per repeat, roughness, pictures. The colour turns the mean
# of the picture into that of the place: and it takes the cast of the camera out.
GROUND = [("meadow", (0.55, 1.45, 1.6), 15, 1, "polyhaven/aerial_grass_rock"),
          ("rock", (1.2, 1.34, 1.55), 20, 1, "polyhaven/marble_cliff_05"),
          ("gravel", (1.45, 1.65, 1.9), 4, 1, "polyhaven/ganges_river_pebbles"),
          ("floor", (0.30, 0.48, 0.42), 6, 1, "polyhaven/forest_ground_04")]

# Clear air at ten in the morning. White in the sun has the sun's radiance: the sky above has a tenth of
# that, the horizon a third, and all of it together lights the shadows with a fifth.
SUN, SUN_COLOR = 2.6, [1, 0.95, 0.86]
SURROUNDINGS = "sky=0.39,0.49,0.69 ground=0.17,0.19,0.13 ambient=1 exposure=1.2 fog=0 shadow_extent=700"
SKY = "0:0.80,0.92,1.05;0.08:0.62,0.80,1.03;0.25:0.30,0.51,0.90;0.5:0.15,0.32,0.72;1:0.08,0.20,0.55"


def add_sky(valley):
    valley.add("Sun", kind="light", light="sun", look_at=[0.25, 0.72, 0.65], intensity=SUN, props={"light.color": SUN_COLOR})
    valley.add("Surroundings", kind="empty", props={"environment": SURROUNDINGS})
    valley.add("Sky", kind="sky",
               props={"sky.sunward": SKY, "sky.clouds": 0.15, "sky.heaps": 0.3, "sky.cloudLow": [0.85, 0.95, 1.12],
                      "sky.cloudHigh": [2.5, 2.45, 2.35], "sky.cloudDrift": [0.004, 0, 0.002],
                      "sky.cloudChange": 0.002})
    valley.add("Air", kind="air", props={"air.haze": 0.00014, "air.hazeColor": [0.44, 0.61, 0.85]})


def build_scene(valley, terrain):
    look = {"terrain.layers": valley.grounds(GROUND), "terrain.relief": 1, "terrain.stains": 0.6, "terrain.growth": 0.7,
            "terrain.growthTo": 1100, "terrain.snow": 1, "terrain.snowFrom": 1650, "terrain.snowFull": 2300}
    valley.add("Valley", kind="terrain", position=convert.middle(), props=dict(terrain, **look))
    add_sky(valley)
    valley.add("Lake", kind="water", size=[2400, 0, 2000], position=[900, 0, 400],
               props={"water.waveSize": 14, "water.deepAt": 9})
    for name in TREES:
        valley.add(name.capitalize(), kind="scatter",
                   props={"node.asset": "models/%s.glb" % name, "scatter.places": "land/%s.txt" % name, "scatter.tint": 0.35})
    for number, (name, rules) in enumerate(SHORE.items()):
        valley.add(name.capitalize(), kind="scatter", position=[600, 0, 400], size=[2400, 0, 2000],
                   props=dict({"node.asset": "models/%s.glb" % name, "scatter.seed": 8 + number, "scatter.tint": 0.5}, **rules))
    valley.add("Boulders", kind="scatter", position=[600, 0, 400], size=[2400, 0, 2000],
               props={"node.asset": "models/mossy_rock.glb", "scatter.density": 40, "scatter.slope": 50,
                      "scatter.high": 12, "scatter.low": 0.1, "scatter.smallest": 0.4, "scatter.largest": 2.2,
                      "scatter.seed": 5})
    valley.add("Camera", kind="camera", position=[30, 3, 20], look_at=[1500, 180, 1080],
               props={"camera.fov": 42, "camera.near": 1})


def main(dem):
    valley = ProjectBuilder(PROJECT, "scenes/valley.daidalos")
    terrain = convert.convert(dem, valley.folder("land"))
    valley.library(os.path.join(HERE, "licences.json"))
    valley.models(["trees/" + name for name in [*TREES, *SHORE]] + ["mossy_rock"])
    build_scene(valley, terrain)
    shutil.copy(os.path.join(HERE, "valley.film"), PROJECT)
    valley.stop()
    print("built", PROJECT)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])

#!/usr/bin/env python3
"""Builds the valley: a real lake, its mountains and its forest as one scene.

    examples/valley/build.py DEM        the folder with the scan (README.md)
    DAI_BIN=...                         another build of `dai`

Everything it writes lies in examples/valley/project/.
"""
import os
import shutil
import sys

import convert

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
from dai_mcp import Engine  # noqa: E402

PROJECT = os.path.join(HERE, "project")
SCENE = "scenes/valley.daidalos"

# The layers of the terrain: colour, metres per repeat, roughness.
GROUND = [("meadow", (0.075, 0.105, 0.035), 7, 0.95), ("rock", (0.27, 0.26, 0.24), 21, 0.85),
          ("gravel", (0.30, 0.28, 0.24), 5, 0.85), ("heath", (0.115, 0.115, 0.045), 11, 0.95)]

SKY = ("sky=0.42,0.58,0.85 ground=0.22,0.22,0.18 ambient=0.75 exposure=0.9 fog=0.00005 fog_color=0.62,0.72,0.85 "
       "shadow_extent=700")


def order(engine, command, **args):
    answer = engine.call(command, args)
    if not answer["ok"]:
        sys.exit("valley: %s: %s" % (command, answer["error"]))
    return answer["data"]


def write_materials():
    folder = os.path.join(PROJECT, "assets", "ground")
    os.makedirs(folder, exist_ok=True)
    for name, color, tile, roughness in GROUND:
        with open(os.path.join(folder, name + ".daimat"), "w") as f:
            f.write("daidalos-material 1\ncolor %g %g %g\nroughness %g\ntriplanar_scale %g\n" % (*color, roughness, tile))


def build_models(engine):
    """Models stay from one build to the next."""
    folder = os.path.join(PROJECT, "assets", "models")
    os.makedirs(folder, exist_ok=True)
    for name in ("conifer", "mossy_rock"):
        out = os.path.join(folder, name + ".glb")
        if not os.path.exists(out):
            order(engine, "model.build", recipe=os.path.join(HERE, "..", "models", name + ".json"), out=out)


def build_scene(engine, terrain):
    before = os.path.join(PROJECT, SCENE)
    if os.path.exists(before):
        os.remove(before)
    order(engine, "scene.create", project=PROJECT, scene=SCENE)

    def add(name, **args):
        order(engine, "scene.add", project=PROJECT, scene=SCENE, name=name, **args)
    layers = ";".join("ground/%s.daimat" % name for name, *_ in GROUND)
    add("Valley", kind="terrain", position=convert.middle(), props=dict(terrain, **{"terrain.layers": layers}))
    add("Lake", kind="water", size=[2400, 0, 2000], position=[900, 0, 400], props={"water.waveSize": 14, "water.deepAt": 9})
    add("Forest", kind="scatter", props={"node.asset": "models/conifer.glb", "scatter.places": "land/trees.txt"})
    add("Boulders", kind="scatter", position=[600, 0, 400], size=[2400, 0, 2000],
        props={"node.asset": "models/mossy_rock.glb", "scatter.density": 40, "scatter.slope": 50, "scatter.high": 12,
               "scatter.low": 0.1, "scatter.smallest": 0.4, "scatter.largest": 2.2, "scatter.seed": 5})
    add("Sun", kind="light", light="sun", look_at=[-0.3, 0.55, 0.75], intensity=2.4, props={"light.color": [1, 0.93, 0.82]})
    add("Surroundings", kind="empty", props={"environment": SKY})
    add("Camera", kind="camera", position=[30, 3, 20], look_at=[1500, 180, 1080], props={"camera.fov": 42, "camera.near": 1})


def main(dem):
    engine = Engine()
    if not os.path.isdir(PROJECT):
        order(engine, "project.create", path=PROJECT)
    land = os.path.join(PROJECT, "assets", "land")
    os.makedirs(land, exist_ok=True)
    terrain = convert.convert(dem, land)
    write_materials()
    build_models(engine)
    build_scene(engine, terrain)
    shutil.copy(os.path.join(HERE, "valley.film"), PROJECT)
    engine.stop()
    print("built", PROJECT)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])

#!/usr/bin/env python3
"""Builds the lake at dawn: a glass mark that glows over water, mist and snowy rock.

    examples/lake/build.py WALLPAPER    the folder of the XoffiOS wallpaper (README.md)
    DAI_BIN=...                         another build of `dai`

Everything it writes lies in examples/lake/project/.
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import convert  # noqa: E402
from project_builder import ProjectBuilder  # noqa: E402
from spruce_wood import SPRUCES  # noqa: E402

PROJECT = os.path.join(HERE, "project")
WATER_LEVEL = 0.3
MARK = 66.0         # metres high

SURROUNDINGS = ("sky=0.060,0.100,0.200 ground=0.024,0.040,0.080 ambient=1 exposure=1 fog=0 "
                "fog_color=0.016,0.032,0.072 ground_fog=0.0032 ground_fog_height=6 shadow_extent=3500")
LIMESTONE = ("limestone", (0.342, 0.332, 0.332), 21, 0.95)

# Radiance over the sine of the height. The summit stands at 0.20, the wide picture ends near 0.33.
SUNRISE = ("0:1.9,0.242,0.0751;0.165:1.9,0.308,0.13;0.196:1.6,0.345,0.179;0.216:0.82,0.25,0.177;"
           "0.234:0.513,0.172,0.188;0.254:0.187,0.0817,0.178;0.28:0.0429,0.0465,0.149;"
           "0.325:0.00556,0.0203,0.0891;0.46:0.000908,0.0044,0.0274;1:0.000361,0.00119,0.00768")
AWAY = ("0:0.0563,0.0415,0.0915;0.17:0.0454,0.0404,0.104;0.22:0.0233,0.0305,0.0979;"
        "0.3:0.00467,0.0151,0.0671;0.46:0.000908,0.0044,0.0263;1:0.000361,0.00119,0.00768")

# Each block of the mark: its colour far from any edge and along the edges.
PIECES = {"light": ((0.0, 0.340, 0.900), (0.110, 0.560, 1.25)), "dark": ((0.0, 0.110, 0.560), (0.040, 0.260, 1.05)),
          "teal_top": ((0.0056, 0.440, 0.565), (0.080, 0.807, 0.807)),
          "teal_bottom": ((0.0056, 0.440, 0.565), (0.080, 0.807, 0.807))}


def add_land(lake, terrain):
    # Snow hides what else grows here, so all of it is rock, also where it is level.
    lake.add("Valley", kind="terrain", position=convert.middle(),
             props=dict(terrain, **{"terrain.layers": ";" + lake.grounds([LIMESTONE]), "terrain.detail": 500,
                                    "terrain.rockFull": 1, "terrain.relief": 1, "terrain.stains": 0.95,
                                    "terrain.snow": 1, "terrain.lowSnow": 0.35}))
    lake.add("Lake", kind="water", position=[0, WATER_LEVEL, -735], size=[2400, 0, 1830],
             props={"water.color": [0.004, 0.012, 0.018], "water.deepColor": [0.0012, 0.0044, 0.0070],
                    "water.waveStrength": 0.3, "water.gusts": 1, "water.flow": [0.05, 0, 0.42]})
    for name in SPRUCES:
        lake.add(name.capitalize(), kind="scatter",
                 props={"node.asset": "models/%s_snow.glb" % name, "scatter.places": "land/%s.txt" % name,
                        "scatter.tint": 0.3})


def add_dawn(lake):
    lake.add("Surroundings", kind="empty", props={"environment": SURROUNDINGS})
    lake.add("Moon", kind="light", light="sun", look_at=[-0.511, 0.454, 0.730], intensity=0.111,
             props={"light.color": [0.552, 0.687, 1.0]})
    lake.add("Dawn", kind="sky",
             props={"sky.sunward": SUNRISE, "sky.away": AWAY, "sky.toward": [0, 0, -1], "sky.clouds": 0.85,
                    "sky.cloudLow": [1.5, 0.313, 0.12], "sky.cloudLowUp": 0.19,
                    "sky.cloudHigh": [0.171, 0.0734, 0.14], "sky.cloudHighUp": 0.31,
                    "sky.cloudDrift": [0.012, 0, 0.004], "sky.cloudChange": 0.004,
                    "sky.stars": 1.6, "sky.starsUp": 0.23})
    lake.add("Air", kind="air", position=[0, WATER_LEVEL, 0],
             props={"air.haze": 0.0001, "air.hazeColor": [0.018, 0.040, 0.130], "air.sunwardColor": [0.130, 0.095, 0.215],
                    "air.toward": [0, 0, -1], "air.banks": 1, "air.bankSize": 77, "air.drift": [1.6, 0, -0.4]})


def add_mark(lake):
    for name, (body, edge) in PIECES.items():
        lake.add("Mark_" + name, position=[0, 0, -400], rotation=[0, 14, 0],
                 props={"node.asset": "models/glass_x.glb#glass_%s,core_%s" % (name, name),
                        "glow.enabled": 1, "glow.brightness": 1.5, "glow.rim": 0.93, "glow.body": body,
                        "glow.edge": edge, "glow.reach": 0.030 * MARK, "glow.sheet": 0.016 * MARK,
                        # The mist would stay dark at an exposure that shows the glass.
                        "glow.front": 26, "glow.back": 82, "glow.size": 0.3 * MARK, "glow.range": 1500})
    # Its dark sides mirror the valley, which hides most of the bright sky.
    lake.add("Around", kind="reflection", position=[0, 12, -334], size=[1000, 400, 1000])


def add_boat(lake):
    lake.add("Boat", position=[-26, WATER_LEVEL, -168], rotation=[0, 160, 0],
             props={"node.asset": "models/rowing_boat.glb"})
    lake.add("Lantern", kind="light", light="point", parent="Boat", position=[0, 0.9, 1.6], intensity=4.4,
             props={"light.color": [1, 0.30, 0.045], "light.range": 60})


def main(wallpaper):
    lake = ProjectBuilder(PROJECT, "scenes/lake.daidalos")
    terrain = convert.convert(wallpaper, lake.folder("land"))
    lake.models(["spruce/%s_snow" % name for name in SPRUCES] + ["lake/glass_x", "lake/rowing_boat"])
    add_land(lake, terrain)
    add_dawn(lake)
    add_mark(lake)
    add_boat(lake)
    lake.add("Camera", kind="camera", position=[0, 7, 0], look_at=[0, 7, -100],
             props={"camera.fov": 20.15, "camera.shift": 0.653, "camera.near": 1, "camera.far": 16000})
    shutil.copy(os.path.join(HERE, "lake.film"), PROJECT)
    lake.stop()
    print("built", PROJECT)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])

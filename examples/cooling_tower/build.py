#!/usr/bin/env python3
"""A cooling tower of concrete panels that is hit at its foot, leaves a crater,
comes down and burns (docs/DESTRUCTION.md).

    examples/cooling_tower/build.py          DAI_BIN=... for another build of `dai`

Everything it writes lies in examples/cooling_tower/project/.
"""
import math
import os
import shutil
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
from project_builder import ProjectBuilder  # noqa: E402
from terrain_png import write_heights, write_weights  # noqa: E402

PROJECT = os.path.join(HERE, "project")
LAND, SAMPLES = 320.0, 513
HEIGHT, ROWS, AROUND = 40.0, 18, 36
BASE_RADIUS, WAIST_RADIUS, WAIST_AT = 15.0, 9.0, 0.76
THICK = 0.5
DAYLIGHT = ("sky=0.40,0.55,0.80 ground=0.16,0.14,0.11 ambient=0.85 exposure=1.35 fog=0.0012 "
            "fog_color=0.55,0.62,0.72 shadow_extent=90")


def radius_at(y):
    """A hyperbola: wide foot, narrow waist, a little wider at the lip."""
    waist = WAIST_AT * HEIGHT
    stretch = waist / math.sqrt((BASE_RADIUS / WAIST_RADIUS) ** 2 - 1)
    return WAIST_RADIUS * math.sqrt(1 + ((y - waist) / stretch) ** 2)


def add_tower(world):
    world.add("Tower", position=[0, 0, 0], kind="empty")
    rise = HEIGHT / ROWS
    concrete = [[0.46, 0.44, 0.40], [0.43, 0.41, 0.38], [0.49, 0.47, 0.43]]
    for row in range(ROWS):
        low, high = radius_at(row * rise), radius_at((row + 1) * rise)
        radius, slope = (low + high) / 2, (high - low) / rise
        for i in range(AROUND):
            angle = (i + (row % 2) * 0.5) * 2 * math.pi / AROUND
            world.add("Panel_%02d_%02d" % (row, i), parent="Tower", motion="static",
                      position=[radius * math.cos(angle), (row + 0.5) * rise, radius * math.sin(angle)],
                      rotation=[math.degrees(math.atan(slope)), 90 - math.degrees(angle), 0],
                      size=[2 * math.pi * radius / AROUND * 1.01, math.hypot(rise, high - low), THICK],
                      color=concrete[(row * 7 + i * 3) % 3], props={"rigidbody.enabled": 0})


def add_land(world):
    folder = world.folder("land")
    side = np.linspace(-LAND / 2, LAND / 2, SAMPLES)
    x, z = np.meshgrid(side, side)
    away = np.hypot(x, z)
    heights = (np.sin(x * 0.05) * np.sin(z * 0.043) * 1.2) * np.clip((away - 45) / 30, 0, 1)
    span = write_heights(os.path.join(folder, "heights.png"), heights)
    layers = world.grounds([("meadow", (0.10, 0.12, 0.05), 3.0, 0.95), ("soil", (0.09, 0.065, 0.045), 2.0, 0.95)])
    world.add("Ground", kind="terrain",
              props=dict(span, **{"terrain.heights": "land/heights.png", "terrain.size": LAND,
                                  "terrain.layers": layers}))


def add_scorch(world):
    """A ragged soft spot of soot: the decal the fire leaves."""
    side = np.linspace(-1, 1, 128)
    x, z = np.meshgrid(side, side)
    angle, away = np.arctan2(z, x), np.hypot(x, z)
    ragged = away * (1 + 0.14 * np.sin(5 * angle) + 0.09 * np.sin(11 * angle + 2))
    cover = np.clip((0.95 - ragged) / 0.4, 0, 1) * 0.9
    soot = np.full_like(cover, 0.09)
    write_weights(os.path.join(world.folder(""), "scorch.png"), np.stack([soot, soot, soot, cover], axis=-1))
    with open(os.path.join(world.folder(""), "scorch.daimat"), "w") as f:
        f.write("daidalos-material 1\nbase_color_map scorch.png\nroughness 0.95\n")


def main():
    shutil.rmtree(PROJECT, ignore_errors=True)
    world = ProjectBuilder(PROJECT, "scenes/tower.daidalos")
    add_land(world)
    add_tower(world)
    add_scorch(world)
    # the clouds of the collapse, and the great one the blow itself raises at the foot
    world.dust_cloud("Dust", **{"emitter.wind": [1.6, 0.2, 0.5]})
    world.dust_cloud("Surge", position=[15, 3.5, 0], **{"emitter.burst": 70, "emitter.box": [16, 2, 24], "emitter.speed": 9.0,
                                 "emitter.spread": 95, "emitter.life": 10.0, "emitter.sizeStart": 7.0,
                                 "emitter.sizeEnd": 17.0, "emitter.wind": [1.6, 0.2, 0.5]})
    world.add("Sun", kind="light", light="sun", rotation=[-42, -30, 0], intensity=3.5)
    world.add("Surroundings", kind="empty", props={"environment": DAYLIGHT})
    shutil.copy(os.path.join(HERE, "strike.js"), os.path.join(world.folder("scripts"), "strike.js"))
    world.add("Strike", kind="empty", script="scripts/strike.js")
    shutil.copy(os.path.join(HERE, "tower.film"), os.path.join(world.project, "tower.film"))
    world.order("shader.build", project=PROJECT)
    world.starts_here("Cooling tower")
    world.stop()


if __name__ == "__main__":
    main()

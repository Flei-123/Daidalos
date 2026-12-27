"""Ice floes on the lake: without them the still water is one flat mirror of the evening sky that
reads as a painted floor. All floes are one model."""
import math
import os

import numpy as np
from coaster import write

CLUSTERS = 170
THICK = 0.05                            # half height of a floe; its middle lies at the water line
SKIRT = 2.0                             # metres of open water at least between a floe and the shore


def floe(dice, x, y, z, size):
    """A slab with a ragged outline: a flat loft whose width changes along its length."""
    turn = dice.uniform(0, math.tau)
    half = [math.cos(turn) * size / 2, 0, math.sin(turn) * size / 2]
    widths = [0.08, *dice.uniform(0.15, 0.65, 5), 0.06]
    return {"type": "loft", "path": [[x - half[0], y, z - half[2]], [x + half[0], y, z + half[2]]],
            "radius": [[i / 6, width * size, THICK] for i, width in enumerate(widths)], "segments": 7, "rings": 6}


def add_ice(place, out_at, region, water, clear, moved):
    """`out_at(x, z)`: metres from the shore onto the water; `region`: west, east, north, south;
    `clear`: the same four of a place that stays open; all in the numbers of the park scene."""
    dice = np.random.default_rng(83)
    west, east, north, south = region
    x, z = dice.uniform(west, east, 4000), dice.uniform(north, south, 4000)
    out = out_at(x, z)
    free = ~((x > clear[0]) & (x < clear[1]) & (z > clear[2]) & (z < clear[3]))
    # floes gather along the banks and thin out towards the middle
    stays = np.flatnonzero((out > SKIRT + 2) & free & (dice.random(len(x)) < np.exp(-out / 40)))[:CLUSTERS]
    shapes = []
    for i in stays:
        # one larger floe with its broken off pieces around it, or they lie like polka dots
        big = min(float(dice.gamma(2.0, 1.3)) + 1.0, 2 * (float(out[i]) - SKIRT), 7.5)
        shapes.append(floe(dice, float(x[i]), water, float(z[i]), big))
        for _ in range(int(dice.integers(2, 9))):
            way, reach = dice.uniform(0, math.tau), big * dice.uniform(0.55, 1.3)
            shapes.append(floe(dice, float(x[i]) + math.cos(way) * reach, water - 0.02,
                               float(z[i]) + math.sin(way) * reach, float(dice.uniform(0.25, 1.1))))
    folder = os.path.join(place.project, "recipes")
    os.makedirs(folder, exist_ok=True)
    recipe = write(folder, "lake_ice", [("snow.daimat", shapes, {})], [0, 0, 0], [0.5])
    place.model("LakeIce", recipe, [moved[0], 0, moved[1]])

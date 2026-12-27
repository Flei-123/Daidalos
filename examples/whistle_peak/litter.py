"""What people dropped and the wind left on the ways: scraps of paper, cups, twigs, clods of slush.
One model per way, so that all of it costs two draw calls."""
import math
import os
import random

from recipe_parts import beam, write


def scraps(dice, west, east, north, south, count):
    paper, dirt = [], []
    for _ in range(count):
        x, z, way = dice.uniform(west, east), dice.uniform(north, south), dice.uniform(0, math.tau)
        along = [math.cos(way), math.sin(way)]

        def spot(reach, height):
            return [x + along[0] * reach, height, z + along[1] * reach]

        kind = dice.random()
        if kind < 0.3:          # a ticket or a torn paper, one end lifted
            paper.append({"type": "loft", "path": [spot(-0.09, 0.022), spot(0.09, dice.uniform(0.025, 0.06))],
                          "radius": [[0, 0.065, 0.004], [1, 0.05, 0.004]], "segments": 4, "rings": 1})
        elif kind < 0.36:       # a paper cup on its side
            paper.append(beam(spot(-0.06, 0.04), spot(0.06, 0.05), 0.042, 7))
        elif kind < 0.65:       # a twig
            dirt.append(beam(spot(-0.17, 0.02), spot(0.17, 0.03), 0.011, 3))
        else:                   # a clod of dirty slush
            dirt.append(beam(spot(-0.04, 0.012), spot(0.04, 0.018), dice.uniform(0.02, 0.055), 5))
    return paper, dirt


def add_litter(place, name, rect, count, seed):
    """`rect`: west, east, north, south of the way."""
    folder = os.path.join(place.project, "recipes")
    os.makedirs(folder, exist_ok=True)
    paper, dirt = scraps(random.Random(seed), *rect, count)
    recipe = write(folder, name, [("paint_cream.daimat", paper, {}), ("rail.daimat", dirt, {})], [0, 0, 0], [0.4, 0.1])
    place.model(name, recipe, [0, 0, 0])

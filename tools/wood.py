"""Plants the trees of examples/models/trees where a laser scan has seen crowns (examples/valley, examples/lake)."""
import os

import numpy as np

# Which model stands for a tree of what height, and how high the model is.
YOUNG, OLD = 10.0, 27.0
SPRUCES = {"spruce_a": 18.0, "spruce_b": 19.0, "spruce_c": 24.0, "spruce_d": 7.0, "spruce_e": 18.0}
LEAFY = {"beech": 15.6, "larch": 20.8}
GROWN = ("spruce_a", "spruce_b", "spruce_e")
BEECHES_UP_TO = 24.0        # metres: higher ones among the light trees are larches
MISSED = 1.2                # metres: the beams of a scan rarely hit the very tip
ROOTED = 0.4                # metres the foot stands below the ground, for slopes
WIDTHS = (0.85, 1.25)       # no two trees of a height are equally broad
LEAN = 1.4                  # degrees, standard deviation


def kinds(height, light, dice):
    """Name of the model of each tree; `light` = chance of each to be a larch or a beech."""
    kind = np.array(GROWN)[dice.integers(0, len(GROWN), len(height))]
    kind[height < YOUNG] = "spruce_d"
    kind[height > OLD] = "spruce_c"
    if light is None:
        return kind
    larch = (height > BEECHES_UP_TO) | (dice.random(len(height)) < 0.3)
    return np.where(dice.random(len(height)) < light, np.where(larch, "larch", "beech"), kind)


def write_places(folder, x, y, z, height, light=None, seed=5):
    """One file of places per model; `y` is the ground, `height` what the scan saw above it."""
    dice, count = np.random.default_rng(seed), len(x)
    yaw = dice.uniform(0, 360, count)
    kind = kinds(height, light, dice)
    width, lean = dice.uniform(*WIDTHS, count), dice.normal(0, LEAN, (2, count))
    for name, tall in dict(SPRUCES, **({} if light is None else LEAFY)).items():
        some = kind == name
        places = np.stack([x, y - ROOTED, z, yaw, (height + MISSED) / tall, width, *lean], axis=1)[some]
        np.savetxt(os.path.join(folder, name + ".txt"), places, "%.2f %.2f %.2f %.0f %.3f %.2f %.1f %.1f",
                   header="x y z yaw scale width lean_x lean_z")
        print(name, len(places))

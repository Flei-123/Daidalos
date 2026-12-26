"""Plants the trees of examples/models/trees where a laser scan has seen crowns (examples/valley, examples/lake)."""
import os

import numpy as np

# Which model stands for a tree of what height, and how high the model is.
YOUNG, OLD = 10.0, 27.0
SPRUCES = {"spruce_a": 18.0, "spruce_b": 19.0, "spruce_c": 24.0, "spruce_d": 7.0, "spruce_e": 18.0}
LEAFY = {"beech_a": 17.0, "beech_b": 21.5, "beech_c": 14.0, "birch_a": 16.3, "birch_b": 13.0, "larch": 20.8}
GROWN = ("spruce_a", "spruce_b", "spruce_e")
BROAD = {"beech_a": 0.4, "beech_c": 0.2, "birch_a": 0.2, "birch_b": 0.2}    # chance of each
TALL_BROAD = 18.0           # metres: from here on a broad tree is the slim beech of a closed wood
BROAD_UP_TO = 24.0          # higher ones among the light trees are larches
MISSED = 1.2                # metres: the beams of a scan rarely hit the very tip
ROOTED = 0.4                # metres the foot stands below the ground, for slopes
WIDTHS = (0.85, 1.25)       # no two trees of a height are equally broad
LEAN = 1.4                  # degrees, standard deviation


def kinds(height, light, dice, winter=False):
    """Name of the model of each tree; `light` = chance of each to be a larch or a broad-leaved one.
    Larches have no winter model, there the slim beech takes their place."""
    kind = np.array(GROWN)[dice.integers(0, len(GROWN), len(height))]
    kind[height < YOUNG] = "spruce_d"
    kind[height > OLD] = "spruce_c"
    if light is None:
        return kind
    larch = (height > BROAD_UP_TO) | (dice.random(len(height)) < 0.3)
    broad = np.where(height > TALL_BROAD, "beech_b", dice.choice(list(BROAD), len(height), p=list(BROAD.values())))
    return np.where(dice.random(len(height)) < light, np.where(larch, "beech_b" if winter else "larch", broad), kind)


def write_places(folder, x, y, z, height, light=None, seed=5, winter=False):
    """One file of places per model; `y` is the ground, `height` what the scan saw above it."""
    dice, count = np.random.default_rng(seed), len(x)
    yaw = dice.uniform(0, 360, count)
    kind = kinds(height, light, dice, winter)
    width, lean = dice.uniform(*WIDTHS, count), dice.normal(0, LEAN, (2, count))
    for name, tall in dict(SPRUCES, **({} if light is None else LEAFY)).items():
        some = kind == name
        places = np.stack([x, y - ROOTED, z, yaw, (height + MISSED) / tall, width, *lean], axis=1)[some]
        np.savetxt(os.path.join(folder, name + ".txt"), places, "%.2f %.2f %.2f %.0f %.3f %.2f %.1f %.1f",
                   header="x y z yaw scale width lean_x lean_z")
        print(name, len(places))

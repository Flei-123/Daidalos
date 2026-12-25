"""Plants the spruces of examples/models/spruce where a laser scan has seen crowns (examples/valley, examples/lake)."""
import os

import numpy as np

# Which spruce stands for a tree of what height, and how high its model is.
YOUNG, OLD = 10.0, 27.0
SPRUCES = {"spruce_a": 18.0, "spruce_b": 19.0, "spruce_c": 24.0, "spruce_d": 7.0, "spruce_e": 18.0}
GROWN = ("spruce_a", "spruce_b", "spruce_e")
MISSED = 1.2                # metres: the beams of a scan rarely hit the very tip
ROOTED = 0.4                # metres the foot stands below the ground, for slopes
WIDTHS = (0.85, 1.25)       # no two trees of a height are equally broad
LEAN = 1.4                  # degrees, standard deviation


def write_places(folder, x, y, z, height, seed=5):
    """One file of places per spruce; `y` is the ground, `height` what the scan saw above it."""
    dice, count = np.random.default_rng(seed), len(x)
    yaw, kind = dice.uniform(0, 360, count), np.array(GROWN)[dice.integers(0, len(GROWN), count)]
    width, lean = dice.uniform(*WIDTHS, count), dice.normal(0, LEAN, (2, count))
    kind[height < YOUNG] = "spruce_d"
    kind[height > OLD] = "spruce_c"
    for name, tall in SPRUCES.items():
        some = kind == name
        places = np.stack([x, y - ROOTED, z, yaw, (height + MISSED) / tall, width, *lean], axis=1)[some]
        np.savetxt(os.path.join(folder, name + ".txt"), places, "%.2f %.2f %.2f %.0f %.3f %.2f %.1f %.1f",
                   header="x y z yaw scale width lean_x lean_z")
        print(name, len(places))

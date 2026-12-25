"""Turns the scan of the XoffiOS wallpaper project into heights and trees for the engine.

Its scripts read the scan (BEV laser scan, CC BY 4.0); here it only gets new axes:
Daidalos looks along -Z, the wallpaper along +Y, so x stays, height becomes y and
distance becomes -z. The camera of the wallpaper stands at the origin.
"""
import os
import sys

import numpy as np
from heights_png import write_heights
from scipy.ndimage import distance_transform_edt, label

SAMPLES, SPACING = 4097, 2.75       # the largest terrain the renderer takes, reaching behind the summit
SIZE = (SAMPLES - 1) * SPACING
BEHIND = 200.0                      # metres of land behind the camera
ROWS_AT_ONCE = 512
LAKE_SURFACE = 0.35                 # the scan holds the water's surface, not its bed
BED_SLOPE, BED_DEPTH = 0.30, 30.0
ROOTED = 0.4                        # metres the foot of a tree stands in the snow
# Which spruce (examples/models/spruce) stands for trees of what height, and its own height.
YOUNG, OLD = 10.0, 27.0
SPRUCES = {"spruce_a": 18.0, "spruce_b": 19.0, "spruce_c": 24.0, "spruce_d": 7.0, "spruce_e": 18.0}
GROWN = ("spruce_a", "spruce_b", "spruce_e")


def heights_above_lake(build_valley, place):
    """Far away the scan with its trees, as in the wallpaper."""
    x = (np.arange(SAMPLES) - SAMPLES // 2) * SPACING
    heights = np.empty((SAMPLES, SAMPLES), np.float32)
    for first in range(0, SAMPLES, ROWS_AT_ONCE):
        away = np.arange(first, min(first + ROWS_AT_ONCE, SAMPLES))[:, None] * SPACING - BEHIND
        east, north = place.to_map(*np.broadcast_arrays(x[None, :], away))
        ground, surface, far = (build_valley.sample(name, east, north)
                                for name in ("ground_near", "surface_near", "ground_far"))
        share = np.clip((away - build_valley.TREE_LIMIT) / build_valley.TREE_BLEND, 0, 1)
        near = ground + (surface - ground) * share
        heights[first:first + ROWS_AT_ONCE] = np.where(np.isnan(near), far, near) - place.LAKE_LEVEL
        print("land", first, flush=True)
    return np.nan_to_num(heights, nan=0.0)


def dig_lake(heights):
    """A bed under the lake in front of the camera, deeper away from the shore."""
    parts, _ = label(heights < LAKE_SURFACE)
    lake = parts == parts[int((BEHIND + 150) / SPACING), SAMPLES // 2]
    depth = np.minimum(distance_transform_edt(lake) * SPACING * BED_SLOPE, BED_DEPTH)
    return np.where(lake, -depth, heights).astype(np.float32)


def write_trees(folder, trees):
    """One file of places per spruce. `trees` are x, distance, ground and height."""
    dice = np.random.default_rng(5)
    yaw = dice.uniform(0, 360, len(trees))
    kind = np.array(GROWN)[dice.integers(0, len(GROWN), len(trees))]
    kind[trees[:, 3] < YOUNG] = "spruce_d"
    kind[trees[:, 3] > OLD] = "spruce_c"
    for name, tall in SPRUCES.items():
        some = trees[kind == name]
        places = np.stack([some[:, 0], some[:, 2] - ROOTED, -some[:, 1], yaw[kind == name], some[:, 3] / tall], axis=1)
        np.savetxt(os.path.join(folder, name + ".txt"), places, "%.2f %.2f %.2f %.0f %.3f", header="x y z yaw scale")
        print(name, len(places))


def convert(wallpaper, folder):
    """Writes the files and returns the props of the terrain node."""
    sys.path.insert(0, os.path.join(wallpaper, "prepare"))
    import build_valley
    import place
    heights = dig_lake(heights_above_lake(build_valley, place))
    # its rows start behind the camera, those of the file at the summit
    metres = write_heights(os.path.join(folder, "heights.png"), heights[::-1])
    write_trees(folder, np.load(os.path.join(wallpaper, "out", "valley.npz"))["trees"])
    return dict(metres, **{"terrain.heights": "land/heights.png", "terrain.size": SIZE})


def middle():
    """Where the terrain node stands."""
    return [0, 0, BEHIND - SIZE / 2]

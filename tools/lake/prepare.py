"""Turns the survey data and outlines of the XoffiOS wallpaper into the files lake_shot reads.

    python3 tools/lake/prepare.py <xoffi-wallpaper> <out folder>

The data stays out of git (BEV laser scan, CC BY 4.0). Daidalos looks along -Z, the
wallpaper along +Y: x stays, height becomes y, distance becomes -z.
"""
import sys
from pathlib import Path

import numpy as np
from scipy.ndimage import distance_transform_edt, label

SAMPLES, SPACING = 4097, 2.75       # the largest terrain the renderer takes, reaching behind the summit
BEHIND = 200.0                      # metres of land behind the camera
ROWS_AT_ONCE = 512
LAKE_SURFACE = 0.35                 # the scan holds the water's surface, not its bed
BED_SLOPE, BED_DEPTH = 0.30, 30.0
PIECES = ("light", "dark", "teal_top", "teal_bottom")


def land(build_valley, place):
    """Heights above the lake; far away the scan with its trees, as in the wallpaper."""
    x = (np.arange(SAMPLES) - SAMPLES // 2) * SPACING
    heights = np.empty((SAMPLES, SAMPLES), np.float32)
    for first in range(0, SAMPLES, ROWS_AT_ONCE):
        away = np.arange(first, min(first + ROWS_AT_ONCE, SAMPLES))[:, None] * SPACING - BEHIND
        east, north = place.to_map(*np.broadcast_arrays(x[None, :], away))
        ground, surface, far = (build_valley.sample(name, east, north) for name in ("ground_near", "surface_near", "ground_far"))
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


def write_land(out, heights):
    with open(out / "land.bin", "wb") as file:
        np.array([SAMPLES], np.uint32).tofile(file)
        np.array([SPACING, -(SAMPLES // 2) * SPACING, BEHIND], np.float32).tofile(file)
        # row 0 is the farthest one: z grows towards the camera
        heights[::-1].tofile(file)


def write_trees(out, trees):
    with open(out / "trees.bin", "wb") as file:
        np.array([len(trees)], np.uint32).tofile(file)
        np.stack([trees[:, 0], trees[:, 2], -trees[:, 1], trees[:, 3]], axis=1).astype(np.float32).tofile(file)


def write_sculpture(out, shapes):
    with open(out / "sculpture.bin", "wb") as file:
        np.array([shapes["extent"]], np.float32).tofile(file)
        for piece in PIECES:
            for part in ("block", "core"):
                outline = shapes[f"{piece}_{part}"][::-1]       # against the clock
                np.array([len(outline)], np.uint32).tofile(file)
                outline.astype(np.float32).tofile(file)


def main():
    source, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    sys.path.insert(0, str(source / "prepare"))
    import build_valley
    import place
    heights = land(build_valley, place)
    # its rows start behind the camera, those of the file at the summit: the last row is z = BEHIND
    write_land(out, dig_lake(heights))
    write_trees(out, np.load(source / "out" / "valley.npz")["trees"])
    write_sculpture(out, np.load(source / "out" / "sculpture.npz"))


if __name__ == "__main__":
    main()

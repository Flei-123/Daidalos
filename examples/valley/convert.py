"""The laser scan of the Gosausee valley as files a scene can name.

heights.png  4097 x 4097 samples of 16 bit, 15.7 km square, metres above the lake
weights.png  what covers the ground: meadow, rock, gravel, floor of the forest
spruce_*.txt, larch.txt, beech.txt: one line per crown the scan has seen (tools/wood.py)

East is +x, south is +z, (0, 0, 0) lies on the lake. The scan holds the surface
of the lake and not its bed, so the bed is made up: it falls away from the shore.
"""
import os

import numpy as np
from scipy import ndimage
from terrain_png import write_heights, write_weights
from wood import write_places

SAMPLES = 4097
SIZE = 15700.0
WEST, NORTH = 4584200.0, 2719800.0      # corner of all windows, EPSG:3035
LAKE = (4584470.0, 2719400.0, 918.0)    # east, north and level of the origin
FAR_CELL, NEAR_CELL = 2.0, 1.0          # metres per value of the windows
LAKE_TOLERANCE = 0.4                    # metres the scanned surface differs from its level
BED_SLOPE, BED_DEPTH = 0.3, 40.0
LOWEST_TREE, HIGHEST_TREE = 4.0, 46.0   # metres of crown above the ground
CROWN = 7                               # metres in which only one top counts
SHIFT = 1.0                             # metres surface and terrain may lie apart sideways in the scan
STANDS = 2.0                            # metres of crown above which the ground counts as wooded
ROCK_SLOPE = (38, 50)                   # degrees between which it takes over
SCREE_SLOPE = (32, 39)
ROCK_HEIGHT = (650, 1150)               # metres above the lake between which plants give up
GROUPS = 45.0                           # metres per value of the noise that groups light trees
SHORE = 1.2                             # metres above the water that waves and high water keep bare


def sampled(window, cell, east, north):
    """Bilinear values of a north-up window at map coordinates; NaN outside."""
    row, column = (NORTH - north) / cell - 0.5, (east - WEST) / cell - 0.5
    return ndimage.map_coordinates(window, [row, column], order=1, mode="nearest")


def ground(dem):
    far = np.load(os.path.join(dem, "ground_far.npy"))
    missing = np.isnan(far)
    # a hole takes what its surroundings average to
    weight = ndimage.gaussian_filter((~missing).astype(np.float32), 8)
    filled = ndimage.gaussian_filter(np.where(missing, 0, far), 8) / np.maximum(weight, 1e-6)
    far = np.where(missing, filled, far)
    # samples lie 1.9 values apart: without this ridges would turn into teeth
    far = ndimage.gaussian_filter(far, 0.7)
    steps = np.linspace(0, SIZE, SAMPLES)
    east, north = np.meshgrid(WEST + steps, NORTH - steps)
    return sampled(far, FAR_CELL, east, north) - LAKE[2]


def dig_lake(heights):
    spacing = SIZE / (SAMPLES - 1)
    flat = np.abs(heights) < LAKE_TOLERANCE
    label, _ = ndimage.label(ndimage.binary_opening(flat, iterations=2))
    row, column = round((NORTH - LAKE[1]) / spacing), round((LAKE[0] - WEST) / spacing)
    # opening has cut the bays, they come back as far as the surface is flat
    lake = ndimage.binary_dilation(label == label[row, column], iterations=4, mask=flat)
    shore = ndimage.distance_transform_edt(lake) * spacing
    bed = -BED_DEPTH * (1 - np.exp(-shore * BED_SLOPE / BED_DEPTH))
    print("lake: %.1f ha" % (lake.sum() * spacing ** 2 / 1e4))
    # ground at exactly the level of the water would flicker through it
    dry = np.where(flat, LAKE_TOLERANCE, heights)
    return np.where(lake, bed, dry)


def on_triangles(heights, x, z):
    """Height as the engine has it: cells split from (1,0) to (0,1)."""
    spacing = SIZE / (SAMPLES - 1)
    u, v = (x + LAKE[0] - WEST) / spacing, (z + NORTH - LAKE[1]) / spacing
    i, j = np.minimum(u.astype(int), SAMPLES - 2), np.minimum(v.astype(int), SAMPLES - 2)
    fx, fz = u - i, v - j
    a, b, c, d = heights[j, i], heights[j, i + 1], heights[j + 1, i], heights[j + 1, i + 1]
    return np.where(fx + fz <= 1, a + (b - a) * fx + (c - a) * fz, d + (c - d) * (1 - fx) + (b - d) * (1 - fz))


def ramp(low, high, value):
    return np.clip((value - low) / (high - low), 0, 1)


def steepness(heights, spacing):
    """Metres of climb per metre."""
    return np.hypot(*np.gradient(heights, spacing))


def crowns(dem):
    """Metres of what stands on the ground. On a wall a metre sideways is several metres up: not a tree."""
    ground_near = np.load(os.path.join(dem, "ground_near.npy"))
    error = SHIFT * steepness(np.nan_to_num(ground_near), NEAR_CELL)
    crown = np.nan_to_num(np.load(os.path.join(dem, "surface_near.npy")) - ground_near)
    return np.where(crown > LOWEST_TREE + error, crown, 0)


def trees(crown, heights):
    """x, ground, z and height of every tree."""
    smooth = ndimage.gaussian_filter(crown, 1.0)
    top = (smooth == ndimage.maximum_filter(smooth, size=CROWN)) & (crown > LOWEST_TREE) & (crown < HIGHEST_TREE)
    row, column = np.nonzero(top)
    x, z = WEST + (column + 0.5) * NEAR_CELL - LAKE[0], LAKE[1] - (NORTH - (row + 0.5) * NEAR_CELL)
    y = on_triangles(heights, x, z)
    dry = y > 0.3
    return x[dry], y[dry], z[dry], crown[row, column][dry]


def light_trees(x, y, z):
    """Chance of a tree to be a larch or a beech. The scan does not tell: they stand in groups, many near the
    shore and hardly any high up."""
    dice, cells = np.random.default_rng(11), int(SIZE / GROUPS) + 2
    noise = sum(ndimage.gaussian_filter(dice.normal(size=(cells, cells)), s) * s for s in (0.8, 2.5))
    at = [(z + NORTH - LAKE[1]) / GROUPS, (x + LAKE[0] - WEST) / GROUPS]
    groups = ndimage.map_coordinates(noise / noise.std(), at, order=1, mode="nearest")
    near_shore = 1 - ramp(4, 40, y)
    return 0.9 * ramp(0.2, 1.4, groups + 1.1 * near_shore) * (1 - ramp(250, 600, y)) + 0.04


def wooded(crown):
    """Share of each terrain sample under trees, NaN where only the coarse scan reaches."""
    share = ndimage.gaussian_filter((crown > STANDS).astype(np.float32), 3)
    steps = np.linspace(0, SIZE, SAMPLES)
    east, north = np.meshgrid(WEST + steps, NORTH - steps)
    row, column = (NORTH - north) / NEAR_CELL - 0.5, (east - WEST) / NEAR_CELL - 0.5
    return ndimage.map_coordinates(share, [row, column], order=1, mode="constant", cval=np.nan)


def cover(heights, wood):
    """Shares of the four layers."""
    slope = np.degrees(np.arctan(steepness(heights, SIZE / (SAMPLES - 1))))
    high = ramp(*ROCK_HEIGHT, heights)
    rock = np.maximum(ramp(*ROCK_SLOPE, slope), high * ramp(5, 20, slope))
    # what falls off a wall lies below it
    under_walls = ramp(0.1, 0.4, ndimage.gaussian_filter(rock, 12))
    scree = (1 - rock) * ramp(*SCREE_SLOPE, slope) * under_walls
    shore = (1 - rock) * (1 - ramp(0.5 * SHORE, SHORE, heights))
    gravel = np.maximum(scree, shore)
    # outside of the fine scan trees grow wherever they can
    floor = np.where(np.isnan(wood), 1 - ramp(500, 800, heights), ramp(0.1, 0.5, np.nan_to_num(wood)))
    # rock shows between trees only where hardly any stand
    rock = rock * (1 - 0.6 * floor)
    gravel = np.minimum(gravel * (1 - floor), 1 - rock)
    floor = np.minimum(floor, 1 - rock - gravel)
    return np.stack([1 - rock - gravel - floor, rock, gravel, floor], axis=-1)


def convert(dem, folder):
    """Writes the files and returns the props of the terrain node."""
    heights = dig_lake(ground(dem))
    crown = crowns(dem)
    metres = write_heights(os.path.join(folder, "heights.png"), heights)
    write_weights(os.path.join(folder, "weights.png"), cover(heights, wooded(crown)))
    x, y, z, height = trees(crown, heights)
    write_places(folder, x, y, z, height, light=light_trees(x, y, z))
    print("heights %s" % metres)
    return dict(metres, **{"terrain.heights": "land/heights.png", "terrain.weights": "land/weights.png",
                           "terrain.size": SIZE})


def middle():
    """Where the terrain node stands."""
    return [WEST + SIZE / 2 - LAKE[0], 0, LAKE[1] - NORTH + SIZE / 2]

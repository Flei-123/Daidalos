"""The laser scan of the Gosausee valley as files a scene can name.

heights.png  4097 x 4097 samples of 16 bit, 15.7 km square, metres above the lake
trees.txt    one line per crown the scan has seen: x y z yaw scale

East is +x, south is +z, (0, 0, 0) lies on the lake. The scan holds the surface
of the lake and not its bed, so the bed is made up: it falls away from the shore.
"""
import os
import struct
import zlib

import numpy as np
from scipy import ndimage

SAMPLES = 4097
SIZE = 15700.0
WEST, NORTH = 4584200.0, 2719800.0      # corner of all windows, EPSG:3035
LAKE = (4584470.0, 2719400.0, 918.0)    # east, north and level of the origin
FAR_CELL, NEAR_CELL = 2.0, 1.0          # metres per value of the windows
LAKE_TOLERANCE = 0.4                    # metres the scanned surface differs from its level
BED_SLOPE, BED_DEPTH = 0.3, 40.0
LOWEST_TREE, HIGHEST_TREE = 4.0, 46.0   # metres of crown above the ground
CROWN = 7                               # metres in which only one top counts
MODEL_HEIGHT = 6.4                      # of examples/models/conifer.json
ROOTED = 0.15                           # metres below the ground, for slopes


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


def trees(dem, heights):
    surface = np.load(os.path.join(dem, "surface_near.npy"))
    crown = np.nan_to_num(surface - np.load(os.path.join(dem, "ground_near.npy")))
    smooth = ndimage.gaussian_filter(crown, 1.0)
    top = (smooth == ndimage.maximum_filter(smooth, size=CROWN)) & (crown > LOWEST_TREE) & (crown < HIGHEST_TREE)
    row, column = np.nonzero(top)
    x, z = WEST + (column + 0.5) * NEAR_CELL - LAKE[0], LAKE[1] - (NORTH - (row + 0.5) * NEAR_CELL)
    y = on_triangles(heights, x, z)
    dry = y > 0.3
    yaw = np.random.default_rng(1).uniform(0, 360, len(x))
    return np.stack([x, y - ROOTED, z, yaw, crown[row, column] / MODEL_HEIGHT], axis=1)[dry]


def write_png16(path, values):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    rows = values.astype(">u2")
    # the difference to the left neighbour packs far better than the height
    left = np.zeros_like(rows)
    left[:, 1:] = rows[:, :-1]
    plain, before = rows.view(np.uint8), left.view(np.uint8)
    lines = np.empty((len(rows), 1 + plain.shape[1]), np.uint8)
    lines[:, 0] = 1
    lines[:, 1:] = plain - before
    head = struct.pack(">IIBBBBB", rows.shape[1], rows.shape[0], 16, 0, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(lines.tobytes(), 6)) +
                chunk(b"IEND", b""))


def convert(dem, folder):
    """Writes both files and returns the props of the terrain node."""
    heights = dig_lake(ground(dem))
    low, high = float(heights.min()), float(heights.max())
    write_png16(os.path.join(folder, "heights.png"), np.rint((heights - low) / (high - low) * 65535))
    places = trees(dem, heights)
    np.savetxt(os.path.join(folder, "trees.txt"), places, "%.2f %.2f %.2f %.0f %.3f", header="x y z yaw scale")
    print("heights %.1f to %.1f m, %d trees" % (low, high, len(places)))
    return {"terrain.heights": "land/heights.png", "terrain.size": SIZE, "terrain.low": low, "terrain.high": high}


def middle():
    """Where the terrain node stands."""
    return [WEST + SIZE / 2 - LAKE[0], 0, LAKE[1] - NORTH + SIZE / 2]

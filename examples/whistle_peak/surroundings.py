"""The high valley around the park: mountains, forest, the road down. Made up, not measured.

Metres, north is -z. The park stands on a level shelf; the ground of the scene lies
BELOW the floors there, so it never shows through or lifts a visitor."""
import os

import numpy as np
from terrain_png import write_heights
from wood import LEAFY, SPRUCES, write_places

SIZE, SAMPLES = 4400.0, 2049
WEST, EAST, NORTH, SOUTH = -27.0, 27.0, -88.0, 74.0    # what the park covers
ROAD_WEST, ROAD_EAST, ROAD_NORTH = -15.0, 15.0, 31.0   # narrower in front of the gate
BELOW = -0.5
PEAKS = 1050.0
TREE_LINE = 330.0
STEEPEST = 47.0           # degrees
SEED = 1961
SNOWFALL = {"Verge": (30, 48, 51), "Street": (12, 60, 0)}     # width, length, middle along the park


def smooth(low, high, x):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def hills(x, z, cell, dice):
    """Smooth noise -1..1 with its slopes, one value per `cell` metres."""
    lattice = dice.uniform(-1, 1, (256, 256))
    u, v = x / cell + 57.3, z / cell + 91.7
    i, j = np.floor(u).astype(int), np.floor(v).astype(int)
    a, b = u - i, v - j
    fade, slope = (lambda t: t * t * t * (t * (t * 6 - 15) + 10)), (lambda t: 30 * t * t * (t * (t - 2) + 1))
    corner = [lattice[(j + dj) & 255, (i + di) & 255] for dj in (0, 1) for di in (0, 1)]
    top, right, down = corner[0], corner[1] - corner[0], corner[2] - corner[0]
    both = corner[0] - corner[1] - corner[2] + corner[3]
    value = top + right * fade(a) + down * fade(b) + both * fade(a) * fade(b)
    return value, slope(a) * (right + both * fade(b)), slope(b) * (down + both * fade(a))


def mountains(x, z, dice):
    """Noise whose fine octaves die on steep ground: ridges stay sharp, slopes run out smoothly, as after erosion."""
    total, size = np.zeros_like(x), 1.0
    slope_x, slope_z = np.zeros_like(x), np.zeros_like(x)
    turn = np.array([[0.8, -0.6], [0.6, 0.8]])
    cell = 760.0
    for _ in range(9):
        value, dx, dz = hills(x, z, cell, dice)
        slope_x, slope_z = slope_x + dx, slope_z + dz
        total += size * value / (1 + slope_x ** 2 + slope_z ** 2)
        size *= 0.5
        x, z = turn[0, 0] * x + turn[0, 1] * z, turn[1, 0] * x + turn[1, 1] * z
        cell *= 0.5
    return total


def away_from(x, z, west, east, north, south):
    return np.hypot(np.maximum(np.maximum(west - x, x - east), 0), np.maximum(np.maximum(north - z, z - south), 0))


def road_middle(z):
    """The road leaves the bus stop to the south and bends down into the valley."""
    return 26 * (1 - np.cos(np.clip(z - 74, 0, 400) / 62))


def settled(ground, spacing):
    """Snow and rubble do not hold on steeper ground: takes the needles off the ridges."""
    most = spacing * np.tan(np.radians(STEEPEST))
    for _ in range(200):
        move = np.zeros_like(ground)
        for axis in (0, 1):
            step = np.diff(ground, axis=axis)
            slide = 0.2 * (np.maximum(step - most, 0) - np.maximum(-step - most, 0))
            above, below = [slice(None)] * 2, [slice(None)] * 2
            below[axis], above[axis] = slice(0, -1), slice(1, None)
            move[tuple(below)] += slide
            move[tuple(above)] -= slide
        ground = ground + move
    return ground


def heights():
    dice = np.random.default_rng(SEED)
    line = np.linspace(-SIZE / 2, SIZE / 2, SAMPLES)
    x, z = np.meshgrid(line, line)
    far = np.minimum(away_from(x, z, WEST, EAST, NORTH, ROAD_NORTH), away_from(x, z, ROAD_WEST, ROAD_EAST, ROAD_NORTH, SOUTH))
    ridge = mountains(x, z, dice)
    # Open to the south, where the valley and the evening sky are.
    south = smooth(-0.2, 0.9, z / np.maximum(np.hypot(x, z), 1))
    rise = smooth(90, 1300, far) * (1 - 0.72 * south)
    slope = np.maximum(far - 24, 0) * 0.20 * (1 - 0.95 * south) - np.maximum(z - 80, 0) * 0.07
    bank = 1.5 * smooth(0.5, 5, far) + 0.5 * hills(x, z, 9.0, dice)[0] * smooth(1, 6, far)
    bank += 1.8 * hills(x, z, 40.0, dice)[0] * smooth(4, 40, far)
    ground = BELOW + bank + slope + rise * PEAKS * (0.42 + 0.62 * ridge)
    ground = settled(ground, line[1] - line[0])
    beside = np.abs(x - road_middle(z))
    level = -0.06 - np.maximum(z - 76, 0) * 0.06
    on_road = smooth(SOUTH - 3, SOUTH, z) * (1 - smooth(3.4, 8.5, beside)) * (z < 480)
    return line, ground * (1 - on_road) + level * on_road, far


def plant(folder, line, ground, far):
    """Spruces on the slopes, bare beeches and birches near the park, all of them out of its way."""
    dice = np.random.default_rng(SEED + 1)
    reach, count = 900.0, 26000
    x, z = dice.uniform(-reach, reach, (2, count))
    cell = line[1] - line[0]
    row, column = np.rint((z + SIZE / 2) / cell).astype(int), np.rint((x + SIZE / 2) / cell).astype(int)
    down, across = np.gradient(ground, cell)
    y, steep = ground[row, column], np.hypot(down, across)[row, column]
    clearing = hills(x, z, 95.0, dice)[0]
    distance = far[row, column]
    chance = np.where(distance < 60, 0.55, 1.0) * smooth(-0.55, 0.1, clearing) * (1 - smooth(TREE_LINE * 0.7, TREE_LINE, y))
    stands = (distance > 4.5) & (np.abs(x - road_middle(z)) > np.where(z > SOUTH - 4, 8, 0)) & (steep < 1.1) & (dice.random(count) < chance)
    x, y, z, distance = x[stands], y[stands], z[stands], distance[stands]
    height = dice.uniform(9, 22, len(x)) * (1 - 0.35 * smooth(TREE_LINE * 0.3, TREE_LINE, y))
    height[distance < 14] *= 0.72
    write_places(folder, x, y, z, height, light=np.where(distance < 40, 0.62, 0.06), seed=SEED, winter=True)


def add_surroundings(place):
    folder = place.folder("land")
    line, ground, far = heights()
    props = write_heights(os.path.join(folder, "heights.png"), ground)
    plant(folder, line, ground, far)
    place.add("Mountains", kind="terrain", position=[0, 0, 0],
              props={**props, "terrain.heights": "land/heights.png", "terrain.size": SIZE, "terrain.detail": 260,
                     "terrain.layers": place.grounds([("snowfield", (0.80, 0.84, 0.90), 9, 0.8), ("cliff", (0.15, 0.15, 0.17), 21, 0.95)]),
                     # no relief and stains: at dusk nobody sees them, and they take 2 ms of the picture
                     "terrain.rockFrom": 41, "terrain.rockFull": 52,
                     "terrain.snow": 1, "terrain.lowSnow": 1})
    for name in [*SPRUCES, *(tree for tree in LEAFY if tree != "larch")]:
        place.models(["trees/%s_snow" % name])
        place.add(name.capitalize(), kind="scatter",
                  props={"node.asset": "models/%s_snow.glb" % name, "scatter.places": "land/%s.txt" % name, "scatter.tint": 0.3})
    for name, (width, length, z) in SNOWFALL.items():
        place.add("Snowfall" + name, kind="snow", size=[width, 5, length], position=[0, 8, z],
                  props={"emitter.rate": width * length * 0.45, "emitter.sizeStart": 0.03, "emitter.sizeEnd": 0.03,
                         "emitter.life": 9, "emitter.warmup": 9, "emitter.wind": [0.35, 0, 0.1]})
    place.add("Air", kind="air", position=[0, 2, 0], props={
        "air.haze": 0.0002, "air.hazeColor": [0.06, 0.085, 0.17], "air.sunwardColor": [0.22, 0.12, 0.14]})


"""The high valley around the park: mountains, forest, the lake, the road down. Made up, not measured.

Metres, north is -z, in the numbers of the park scene; the lake scene is moved by LAKE_SCENE. The park stands on a level shelf; the ground of the scene lies
BELOW the floors there, so it never shows through or lifts a visitor."""
import functools
import os

import coaster
import rides
import numpy as np
from ice import add_ice
from terrain_png import write_heights
from wood import LEAFY, SPRUCES, write_places

SIZE, SAMPLES = 4400.0, 2049
WEST, EAST, NORTH, SOUTH = -27.0, 27.0, -88.0, 74.0    # what the park covers
ROAD_WEST, ROAD_EAST, ROAD_NORTH = -15.0, 15.0, 31.0   # narrower in front of the gate
SHORE = (18.0, 140.0, -76.0, -44.0)     # the level strip beside the lake: west, east, north, south
THEATRE = (-30.0, 19.0, -128.0, -60.0)  # the lake keeps 3 to 13 m away from it
LAKE = (105.0, -190.0, 190.0, 130.0)    # middle and radii of the water
LAKE_BED, WATER = -4.0, -0.8
JETTY_X = 66.0            # the lake scene's jetty, in the numbers of the park scene: straight banks only there
LAKE_SCENE = (-26.0, 60.0)              # what the lake scene adds to x and z
BELOW = -0.5
PEAKS = 1050.0
TREE_LINE = 330.0
# Above the shoulder a summit only gains part of its height: taller ones end as smooth needles.
SHOULDER, ABOVE_IT = 750.0, 420.0
STEEPEST = 47.0           # degrees
SEED = 1961
# Cell and height in metres of the ribs in the rock of the summits, coarse to fine.
CRAGS = ((180.0, 60.0), (78.0, 30.0), (31.0, 11.0))
BAND, WALL = 105.0, 0.72    # metres from ledge to ledge of the rock, share of each band that is wall
# A slope is snow up to this up-part of its normal (terrain.ledge): steeper ground shows rock.
LEDGE = 1.1
# Width, length and middle of each shower: it only falls where somebody walks.
PARK_SNOWFALL = {"Verge": (30, 48, 0, 51), "Street": (12, 60, 0, 0), "Square": (48, 48, 0, -55)}
LAKE_SNOWFALL = {"Shore": (118, 30, 53, 0)}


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


def tongues(along, seed, from_jetty=np.inf):
    """Metres the land reaches further into the lake at `along` metres of a straight bank."""
    dice = np.random.default_rng(SEED + seed)
    wide = hills(along, np.zeros_like(along), 17.0, dice)[0]
    fine = hills(along, np.zeros_like(along), 5.0, dice)[0]
    return np.maximum(2.5 + 9 * wide + 3 * fine, 0) * smooth(6, 16, from_jetty)


def lake(x, z, dice):
    """Metres from the shore out onto the water, negative on land."""
    west, east, north, south = SHORE
    middle_x, middle_z, wide, long = LAKE
    round_ = (1 - np.hypot((x - middle_x) / wide, (z - middle_z) / long)) * long + 9 * hills(x, z, 45.0, dice)[0]
    # Land only grows into the water: the shore path and what stands on it stay dry.
    bank_z = north + 2 - tongues(x, 91, np.abs(x - JETTY_X))
    before_the_path = np.minimum(np.minimum(x - west - 4 - tongues(z, 92), east - x), np.minimum(z + 130, bank_z - z))
    out = np.maximum(np.minimum(round_, bank_z - z), before_the_path)
    # Its own dice: one more draw from the shared ones would move every mountain.
    bank = 3 + 5 * (1 + hills(x, z, 19.0, np.random.default_rng(SEED + 7))[0])
    return np.minimum(out, away_from(x, z, *THEATRE) - bank)


def cleared(line, ground):
    """The coaster keeps its height above the ground: hills make way for it."""
    cell, reach = line[1] - line[0], 14
    for _, (x, y, z), *_ in coaster.line()[::4]:
        column, row = (int(round((v + SIZE / 2) / cell)) for v in (x - LAKE_SCENE[0], z - LAKE_SCENE[1]))
        window = np.s_[row - reach:row + reach + 1, column - reach:column + reach + 1]
        beside = cell * np.hypot(*np.mgrid[-reach:reach + 1, -reach:reach + 1])
        ground[window] = np.minimum(ground[window], np.maximum(y - 2.6, BELOW) + 0.7 * np.maximum(beside - 5, 0))
    return ground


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


def crags(x, z, ground, far, spacing):
    """Ledges and ribs on the steep summits. The noise there is smooth, and a smooth wall is one
    flat colour from afar: snow only shows the rock's shape where something is level enough to hold it."""
    down, across = np.gradient(ground, spacing)
    steep = smooth(0.75, 1.15, np.hypot(down, across) / np.tan(np.radians(STEEPEST))) * smooth(150, 500, far)
    dice = np.random.default_rng(SEED + 11)         # its own, so that no mountain moves
    ribs = sum(height * (0.5 - np.abs(hills(x, z, cell, dice)[0]) * 1.6) for cell, height in CRAGS)
    # the bands wander and dip, or they would be contour lines
    wander = 1.5 * ribs + 80 * hills(x, z, 290.0, dice)[0] + 26 * hills(x, z, 67.0, dice)[0]
    band = (ground + wander) / BAND
    ledged = (np.floor(band) + smooth(1 - WALL, 1, band % 1)) * BAND - wander
    held = 0.7 * smooth(-0.25, 0.45, hills(x, z, 210.0, dice)[0])      # ledges come and go along a wall
    return ground + steep * (held * (ledged - ground) + ribs)


@functools.cache
def heights():
    """Line of samples, ground over it, metres from what is built. The same for both scenes that lie in this valley."""
    dice = np.random.default_rng(SEED)
    line = np.linspace(-SIZE / 2, SIZE / 2, SAMPLES)
    x, z = np.meshgrid(line, line)
    far = np.minimum(away_from(x, z, WEST, EAST, NORTH, ROAD_NORTH), away_from(x, z, ROAD_WEST, ROAD_EAST, ROAD_NORTH, SOUTH))
    out = lake(x, z, dice)
    far = np.minimum(far, away_from(x, z, *rides.FAIRGROUND))
    far = np.minimum(np.minimum(far, away_from(x, z, *SHORE)), np.maximum(-out, 0) * 0.8)
    ridge = mountains(x, z, dice)
    # Open to the south, where the valley and the evening sky are.
    south = smooth(-0.2, 0.9, z / np.maximum(np.hypot(x, z), 1))
    rise = smooth(90, 1300, far) * (1 - 0.72 * south)
    slope = np.maximum(far - 24, 0) * 0.20 * (1 - 0.95 * south) - np.maximum(z - 80, 0) * 0.07
    # The edge of the shelf wanders, or the snow of the park would end in a ruled line.
    edge = far - 1.6 - 1.6 * hills(x, z, 11.0, dice)[0]
    bank = 1.5 * smooth(0, 7, edge) + 0.5 * hills(x, z, 9.0, dice)[0] * smooth(1, 6, edge)
    bank += 1.8 * hills(x, z, 40.0, dice)[0] * smooth(4, 40, far)
    ground = BELOW + bank + slope + rise * PEAKS * (0.42 + 0.62 * ridge)
    ground = np.where(ground > SHOULDER, SHOULDER + ABOVE_IT * np.tanh((ground - SHOULDER) / ABOVE_IT), ground)
    ground = settled(ground, line[1] - line[0])
    ground = crags(x, z, ground, far, line[1] - line[0])
    ground = np.where(out > -3, np.minimum(ground, BELOW + (LAKE_BED - BELOW) * smooth(-1.5, 7, out)), ground)
    ground = cleared(line, ground)
    beside = np.abs(x - road_middle(z))
    level = -0.06 - np.maximum(z - 76, 0) * 0.06
    on_road = smooth(SOUTH - 3, SOUTH, z) * (1 - smooth(3.4, 8.5, beside)) * (z < 480)
    return line, ground * (1 - on_road) + level * on_road, far


def plant(folder, line, ground, far, clear):
    """Spruces on the slopes, bare beeches and birches near the park, all of them out of its way and out of `clear`."""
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
    stands &= away_from(x, z, *clear) > 0
    track = np.array([point for _, point, *_ in coaster.line()[::6]]) - [LAKE_SCENE[0], 0, LAKE_SCENE[1]]
    stands[stands] = [np.hypot(track[:, 0] - a, track[:, 2] - b).min() > 6 for a, b in zip(x[stands], z[stands])]
    x, y, z, distance = x[stands], y[stands], z[stands], distance[stands]
    height = dice.uniform(9, 22, len(x)) * (1 - 0.35 * smooth(TREE_LINE * 0.3, TREE_LINE, y))
    height[distance < 14] *= 0.72
    write_places(folder, x, y, z, height, light=np.where(distance < 40, 0.62, 0.06), seed=SEED, winter=True)


def height_at(line, ground):
    """A function of x and z in the numbers of the lake scene, where the coaster is at home."""
    cell = line[1] - line[0]

    def look(x, z):
        column, row = (int(round((v + SIZE / 2) / cell)) for v in (x - LAKE_SCENE[0], z - LAKE_SCENE[1]))
        return float(ground[row, column])
    return look


def add_surroundings(place, snowfall, moved=(0.0, 0.0), clear=(0, 0, 0, 0)):
    """`moved`: what this scene adds to x and z; `clear`: west, east, north, south of a place without trees. Answers with the height of the ground, see height_at."""
    line, ground, far = heights()
    folder = place.folder("land")
    props = write_heights(os.path.join(folder, "heights.png"), ground)
    trees = os.path.basename(place.scene)[:-len(".daidalos")]
    plant(place.folder("land/" + trees), line, ground, far, clear)
    place.add("Mountains", kind="terrain", position=[moved[0], 0, moved[1]],
              props={**props, "terrain.heights": "land/heights.png", "terrain.size": SIZE, "terrain.detail": 260,
                     # the snow of the floors, so that no edge shows where they meet
                     "terrain.layers": "snow.daimat;" + place.grounds([("cliff", (0.15, 0.15, 0.17), 21, 0.95)]),
                     # no relief and stains: at dusk nobody sees them, and they take 2 ms of the picture
                     "terrain.rockFrom": 41, "terrain.rockFull": 52, "terrain.ledge": LEDGE,
                     "terrain.snow": 1, "terrain.lowSnow": 1})
    for name in [*SPRUCES, *(tree for tree in LEAFY if tree != "larch")]:
        place.models(["trees/%s_snow" % name])
        place.add(name.capitalize(), kind="scatter", position=[moved[0], 0, moved[1]],
                  props={"node.asset": "models/%s_snow.glb" % name, "scatter.places": "land/%s/%s.txt" % (trees, name), "scatter.tint": 0.3})
    for name, (width, length, x, z) in snowfall.items():
        place.add("Snowfall" + name, kind="snow", size=[width, 5, length], position=[x, 8, z],
                  props={"emitter.rate": width * length * 0.45, "emitter.sizeStart": 0.03, "emitter.sizeEnd": 0.03,
                         "emitter.life": 9, "emitter.warmup": 9, "emitter.wind": [0.35, 0, 0.1]})
    # night mist in the colour of the sky behind it: far things fall back, lamps stand out
    place.add("Air", kind="air", position=[0, 2, 0], props={"air.haze": 0.0004})
    return height_at(line, ground)



def add_lake(place, moved):
    """Open water among ice; it only reaches to the north, the low land in the south is dry."""
    west, east, north, south = LAKE[0] - LAKE[2] * 1.2, LAKE[0] + LAKE[2] * 1.2, LAKE[1] - LAKE[3] * 1.3, SHORE[2] + 6
    place.add("Lake", kind="water", position=[(west + east) / 2 + moved[0], WATER, (north + south) / 2 + moved[1]],
              size=[east - west, 0, south - north],
              props={"water.color": [0.006, 0.014, 0.022], "water.deepColor": [0.0015, 0.004, 0.009], "water.deepAt": 3,
                     "water.waveSize": 4, "water.waveStrength": 0.45, "water.gusts": 0.8, "water.flow": [0.05, 0, 0.12]})
    add_ice(place, lambda x, z: lake(x, z, np.random.default_rng(SEED)), (west, east, north, SHORE[2] + 6), WATER,
            (JETTY_X - 9, JETTY_X + 9, SHORE[2] - 45, SHORE[2] + 6), moved)

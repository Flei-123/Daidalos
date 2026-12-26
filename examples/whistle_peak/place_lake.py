"""Places 5 and 6: the lake shore with its jetty, and the coaster that crosses the park."""
import math

from greybox import CREAM, DARK, FLOOR, HIDE, KEY, RED, SNOW, TEAL, WALL, WOOD, Place

SHORE, BANK = -14, 14           # z of the water's edge and of the wall behind the path
WEST, EAST = -6, 112
WATER = [0.05, 0.1, 0.16]

# The coaster: up on the chain, over the lake, over the roofs of the park, down to the tunnel.
TRACK = [(101, 1.0, -4), (101, 1.4, -14), (101, 16, -48), (99, 30, -80), (88, 32.5, -96), (70, 31, -100), (48, 15, -92),
         (28, 7, -78), (8, 13, -62), (-16, 21, -44), (-40, 17, -22), (-52, 9, 6), (-54, 16, 38), (-50, 22, 74),
         (-30, 18, 104), (0, 9, 112), (30, 13, 104), (48, 8, 80), (52, 3, 52), (52, 1.1, 36), (52, 1.0, 30)]


def build(out):
    lake = Place(out, "scenes/lake.daidalos")
    lake.ornament("Mountain", [700, 0.2, 700], [40, -1.2, 0], SNOW)
    lake.floor("Shore", WEST, EAST, SHORE, BANK, SNOW)
    lake.block("Lake", [400, 0.2, 220], [40, -0.9, SHORE - 110], WATER)
    lake.wall("BankWall", [WEST, BANK], [EAST, BANK], 3, color=WALL)
    lake.wall("WestWall", [WEST, SHORE], [WEST, BANK], 3)
    lake.wall("EastWall", [EAST, SHORE], [EAST, BANK], 3)
    shore(lake)
    jetty(lake, 40)
    station(lake)
    track(lake)
    below(lake)
    lake.parade([72.5, 11.2], 0, wakes="generator", speed=1.1, sight=12)
    for i, (x, z) in enumerate([(72.5, 4), (60, -4), (46, -10), (44, 2), (64, 6), (82, -8)]):
        lake.mark("Route%d" % i, [x, 0, z])
    lake.inhabitants([0, 0], facing=-90, light="fog")
    return lake


def shore(lake):
    lake.mark("FromTheatre", [-3, 0.45, 0], "checkpoint.js")
    lake.block("Path", [100, 0.02, 3], [50, 0.01, 0], FLOOR)
    for i in range(12):
        if i != 4:
            x = WEST + 5 + i * 9.6
            lake.block("Railing%d" % i, [9.4, 0.1, 0.1], [x, 1, SHORE + 0.3], DARK)
            lake.block("RailPost%d" % i, [0.12, 1, 0.12], [x, 0.5, SHORE + 0.3], DARK)
    for i, (x, z, turn) in enumerate([(12, -9, 20), (20, -10, -10), (54, -10, 5), (66, -9, 30), (88, -8, 0)]):
        lake.block("Boat%d" % i, [1.7, 1.1, 4.2], [x, 0.55, z], [CREAM, RED, TEAL][i % 3], rotation=[0, 90 + turn, 0])
    sheds(lake)
    lake.thing("Horn", [0.5, 0.4, 0.4], [16, 1.6, 3], "musicbox.js", radius=40, seconds=10, text="@use.horn",
               caption="@sound.horn")
    lake.block("HornPost", [0.15, 1.5, 0.15], [16, 0.75, 3], DARK)
    for i, x in enumerate((4, 26, 50, 74)):
        lake.bulbs("PathLights%d" % i, [x - 5, 3.6, 3.5], [x + 5, 3.6, 3.5], 7)
    for i, (x, z, turn) in enumerate([(10, 6, -160), (46, 8, 180), (92, 6, -150)]):
        lake.block("ScreenPost%d" % i, [0.3, 1.4, 0.3], [x, 0.7, z], DARK)
        lake.television("TV%d" % i, [x, 1.7, z], turn=turn)
    lake.note(5, [29, 0.82, 11])
    lake.pin(8, [12, 0.1, -11.5])
    lake.pin(9, [88, 0.1, -11])


def sheds(lake):
    """Two boat sheds. In the first one there is a place to hide, the second one is shut."""
    lake.room("ShedA", 24, 34, 7, BANK - 0.4, 3, WOOD, north=[(3.5, 3)])
    lake.block("ShedTable", [2, 0.8, 0.8], [29, 0.4, 11], WOOD)
    lake.hideout("ShedLocker", [32.8, 12.6], [1, 0])
    lake.hideout("NetHut", [58, 11.5], [0, 1])
    lake.hideout("KioskHut", [86, 11.5], [0, 1])
    lake.room("ShedB", 68, 77, 7, BANK - 0.4, 3, WOOD, north=[(3, 3)])
    lake.door("ShedDoor", [3, 2.6, 0.15], [72.5, 1.3, 6.7], [3.1, 0, 0], HIDE, "gate.js", flag="generator")


def jetty(lake, x):
    """Out to the generator; the only way back is the same."""
    lake.block("Jetty", [3.4, 1, 27], [x, -0.5, SHORE - 13.5], WOOD)
    for side in (-1, 1):
        lake.block("JettyRail%d" % side, [0.1, 1, 27], [x + side * 1.6, 0.5, SHORE - 13.5], DARK)
    lake.block("JettyHead", [9, 1, 9], [x, -0.5, SHORE - 31.4], WOOD)
    lake.room("PumpHouse", x - 4.2, x + 4.2, SHORE - 35.6, SHORE - 27.2, 3, WALL, south=[(3.2, 2)])
    lake.thing("Generator", [2.4, 1.3, 1.2], [x, 0.65, SHORE - 34.2], "crank.js")
    lake.hideout("PumpLocker", [x + 3.2, SHORE - 30], [1, 0])
    lake.lamp("PumpLamp", [x, 2.7, SHORE - 31], 3, 8)
    lake.pin(10, [x - 3.4, 0.1, SHORE - 34.8])


def station(lake):
    """The platform of the coaster at the east end of the path."""
    lake.block("Platform", [5, 0.12, 14], [97.6, 0.06, -2], FLOOR)
    lake.block("PlatformRoof", [9, 0.25, 15], [99, 4.4, -2], RED)
    for i, z in enumerate((-8.5, 4.5)):
        lake.block("RoofPost%d" % i, [0.3, 4.3, 0.3], [95.5, 2.15, z], DARK)
    lake.thing("Breaker", [0.25, 1.1, 0.8], [96, 1.3, 7], "breaker.js")
    lake.block("BreakerWall", [0.3, 2.4, 2], [95.7, 1.2, 7], WALL)
    lake.bulbs("StationLights", [95, 3.9, -7], [95, 3.9, 4], 9, flag="coaster")
    lake.lamp("StationLamp", [97, 3.8, 0], 3, 10)
    car = TRACK[0]
    lake.block("CoasterCar", [1.3, 0.7, 2.6], [car[0], car[1] - 0.1, car[2]], TEAL, motion="kinematic", script="coaster.js")
    lake.mark("Checkpoint", [92, 0.45, 2], "checkpoint.js{radius=5}")


def between(i, t):
    """The same curve as kit.ride's."""
    last = len(TRACK) - 1
    a, b, c, d = (TRACK[max(0, min(last, k))] for k in (i - 1, i, i + 1, i + 2))
    return [0.5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t * t
                   + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t ** 3) for k in range(3)]


def track(lake):
    for i, point in enumerate(TRACK):
        lake.mark("Track%d" % i, list(point))
    pieces = 4
    points = [between(i, j / pieces) for i in range(len(TRACK) - 1) for j in range(pieces)] + [list(TRACK[-1])]
    for i, (a, b) in enumerate(zip(points, points[1:])):
        d = [q - p for p, q in zip(a, b)]
        length = math.hypot(*d)
        lake.ornament("Rail%d" % i, [1.1, 0.12, length + 0.15], [(p + q) / 2 - (0.55 if k == 1 else 0) for k, (p, q) in enumerate(zip(a, b))],
                      RED, rotation=[math.degrees(math.asin(d[1] / length)), math.degrees(math.atan2(-d[0], -d[2])), 0])
        if i % 3 == 0 and a[1] > 3:
            lake.ornament("Pylon%d" % i, [0.35, a[1] + 0.4, 0.35], [a[0], (a[1] - 1.4) / 2, a[2]], WALL)
    lake.floor("RideEnd", 47, 57, 26, 40, FLOOR)


def below(lake):
    """What the ride goes over: the park of the first scene, as silhouettes with their lights."""
    x, z = -26, 60          # where the street is seen from here
    for side in (-1, 1):
        lake.ornament("FarShops%d" % side, [8, 6, 60], [x + side * 10, 2, z], WALL)
    for i in range(6):
        for k in range(5):
            lake.ornament("FarBulb%d_%d" % (i, k), [0.35, 0.35, 0.35], [x - 5 + k * 2.5, 4.6, z - 25 + i * 10], CREAM,
                          kind="sphere", props={"material": "bulb.daimat"})
    lake.ornament("FarCarousel", [15, 5, 15], [x, 1.5, z - 54], RED, kind="cylinder")
    lake.ornament("FarTheatre", [30, 9, 20], [x + 4, 3, z - 94], WALL)
    lake.ornament("FarGate", [9, 5, 1], [x, 2, z + 30], TEAL)
    lake.ornament("TunnelFront", [12, 7, 1], [52, 2.5, 25], DARK)
    lake.pin(11, [14.6, 0.1, 12.6])

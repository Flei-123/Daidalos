"""The platform from outside: what stands on the deck of examples/storm_sea/rig.py. Recipes in metres, feet at y = 0;
every group of windows and lamps is a part of its own, so that it can go dark alone."""
import math

from forms import MATERIALS, glowing, recipe
from parts import aged, box, painted, part, pipe

MATERIALS.update({
    "hull_white": painted([0.50, 0.50, 0.46], aged("rust", 0.85, 3, 4)),
    "hull_yellow": painted([0.58, 0.31, 0.03], aged("rust", 0.75, 4, 3)),
    "hull_red": painted([0.40, 0.045, 0.025], aged("rust", 0.6, 6, 3)),
    "hull_dark": painted([0.07, 0.078, 0.08], aged("rust", 0.6, 7, 3)),
    "window_warm": glowing([1.0, 0.60, 0.26], 5),
    "window_cold": glowing([0.75, 0.90, 1.0], 3),
    "beacon": glowing([1.0, 0.05, 0.02], 14),
    "flood": glowing([1.0, 0.86, 0.66], 22),
})
STOREYS, STOREY = 4, 3.1
DERRICK = 38.0


def bar(a, b, radius):
    """Ends a little early: bars that share a point would be one torn body to the mesh check."""
    short = 0.01 / math.dist(a, b)
    return pipe([[round(p + (q - p) * t, 3) for p, q in zip(a, b)] for t in (short, 1 - short)], radius, 6, 1)


def lattice(corners, stations, leg, brace):
    """Four legs from station to station with rings and crossed braces. corners(t) gives the four points."""
    shapes = []
    rows = [corners(t) for t in stations]
    for low, high in zip(rows, rows[1:]):
        for i in range(4):
            j = (i + 1) % 4
            shapes += [bar(low[i], high[i], leg), bar(high[i], high[j], brace), bar(low[i], high[j], brace), bar(low[j], high[i], brace)]
    return shapes


def derrick():
    def corners(t):
        half, y = 4.2 - 3.0 * t, 1.0 + (DERRICK - 1.0) * t
        return [[half, y, half], [-half, y, half], [-half, y, -half], [half, y, -half]]

    legs = lattice(corners, [i / 9 for i in range(10)], 0.17, 0.075)
    crown = [box([3.4, 0.35, 3.4], [0, DERRICK, 0], 0.03), box([1.2, 1.6, 1.2], [0, DERRICK + 0.9, 0], 0.03)]
    floor = [box([10, 0.6, 10], [0, 1.0, 0], 0.04), box([4.0, 3.0, 3.0], [-2.8, 2.7, 3.0], 0.05), box([9.6, 2.2, 0.15], [0, 2.4, -4.9], 0.02), box([0.15, 2.2, 9.6], [4.9, 2.4, 0], 0.02)]
    string = [bar([0, 1.0, 0], [0, DERRICK, 0], 0.11), box([1.0, 2.4, 1.0], [0, 15.0, 0], 0.08)]
    board = [box([4.6, 0.12, 2.4], [0, 1 + 37 * 0.62, 1.7], 0.02)]
    lamps = [box([0.34, 0.34, 0.34], [s * (4.28 - 3.0 * t), 1.0 + 37 * t, z * (4.28 - 3.0 * t)], 0.05) for t in (0.111, 0.333, 0.555, 0.777, 0.97) for s, z in ((1, 1), (-1, 1), (1, -1))]
    tip = [box([0.5, 0.6, 0.5], [0, DERRICK + 2.0, 0], 0.08)]
    return recipe("derrick", [part("legs", "hull_red", *legs), part("crown", "hull_dark", *crown, *board), part("floor", "hull_dark", *floor), part("string", "steel", *string),
                              part("lamps", "flood", *lamps), part("tip", "beacon", *tip)], 1024, 4)


def quarters():
    """Where the crew lives: four storeys of windows, walkways around them and a deck for helicopters on top."""
    w, d = 13.0, 9.0
    storeys, walks, frames, warm, cold = [], [], [], [], []
    for k in range(STOREYS):
        y = STOREY * k
        storeys.append(box([w, STOREY - 0.12, d], [0, y + STOREY / 2, 0], 0.04))
        walks.append(box([w + 2.2, 0.12, d + 2.2], [0, y + STOREY - 0.05, 0], 0.02))
        for z in (-d / 2 - 1.05, d / 2 + 1.05):
            walks += [box([w + 2.2, 0.05, 0.05], [0, y + STOREY + h, z], 0.01) for h in (0.55, 1.05)]
        for x in (-w / 2 - 1.05, w / 2 + 1.05):
            walks += [box([0.05, 0.05, d + 2.2], [x, y + STOREY + h, 0], 0.01) for h in (0.55, 1.05)]
        for side, count, reach in (("z", 7, w), ("x", 5, d)):
            for i in range(count):
                u = reach * ((i + 0.5) / count - 0.5)
                for s in (-1, 1):
                    at = [u, y + 1.7, s * (d / 2 + 0.02)] if side == "z" else [s * (w / 2 + 0.02), y + 1.7, u]
                    size = [1.0, 0.95, 0.06] if side == "z" else [0.06, 0.95, 1.0]
                    frames.append(box([c + 0.16 if c > 0.5 else 0.05 for c in size], at, 0.01))
                    pick = (i * 7 + k * 5 + (3 if s > 0 else 0) + (2 if side == "x" else 0)) % 9
                    if pick < 6:
                        (cold if pick == 4 else warm).append(box(size, at, 0.01))
    top = STOREY * STOREYS
    pad = {"type": "lathe", "segments": 8, "at": [3.0, top + 2.6, 0], "profile": [[0, 0], [7.4, 0], [8.0, 0.25], [8.0, 0.45], [0, 0.45]]}
    props = [bar([3 + x, top, z], [3 + 1.35 * x, top + 2.6, 1.35 * z], 0.16) for x in (-3.4, 3.4) for z in (-3.2, 3.2)]
    masts = [bar([-5.4, top, -3], [-5.4, top + 9, -3], 0.09), bar([-4.4, top, 3], [-4.4, top + 6, 3], 0.06), box([2.4, 1.6, 2.0], [-4.6, top + 0.8, 0], 0.05)]
    return recipe("quarters", [part("storeys", "hull_white", *storeys), part("walks", "hull_yellow", *walks), part("frames", "hull_dark", *frames),
                               part("pad", "hull_dark", pad, *props, *masts), part("warm", "window_warm", *warm), part("cold", "window_cold", *cold)], 2048, 6)


def crane():
    def corners(t):
        half, x = 0.75 - 0.5 * t, 24.0 * t
        return [[x, half, half], [x, half, -half], [x, -half, -half], [x, -half, half]]

    boom = lattice(corners, [i / 12 for i in range(13)], 0.07, 0.035)
    post = {"type": "lathe", "segments": 32, "profile": [[0, 0], [1.25, 0], [1.25, 6.4], [1.7, 6.6], [1.7, 7.2], [0, 7.2]]}
    cab = [box([3.4, 2.4, 2.6], [-0.9, 8.4, 0], 0.06), box([1.5, 1.9, 1.4], [1.2, 8.3, 1.7], 0.05), box([1.8, 1.6, 2.4], [-3.0, 8.2, 0], 0.06)]
    lines = [bar([-1.4, 12.6, 0], [21.5, 19.6, s * 0.2], 0.03) for s in (-1, 1)] + [bar([23.0, 19.6, 0], [23.0, 8.0, 0], 0.025)]
    gantry = [bar([-1.8, 9.4, s * 0.9], [-1.4, 12.6, s * 0.2], 0.10) for s in (-1, 1)]
    return recipe("crane", [part("post", "hull_yellow", post, *cab, *gantry), part("boom", "hull_yellow", *boom, at=[0.6, 8.4, 0], rotate=[0, 0, 26]),
                            part("lines", "hull_dark", *lines), part("glass", "window_cold", box([0.05, 0.9, 1.1], [1.97, 8.6, 1.7], 0.01)),
                            part("lamp", "beacon", box([0.3, 0.3, 0.3], [22.4, 19.6, 0], 0.05))], 1024, 4)


def process():
    """Vessels, ducts and pipes that fill the deck, and the boom that carries the flare."""
    vessels = [{"type": "lathe", "segments": 32, "at": [x, 1.2 + r, -3.5], "rotate": [90, 0, 0], "profile": [[0, 0], [r * 0.7, 0.2], [r, 0.8], [r, 7.2], [r * 0.7, 7.8], [0, 8]]} for x, r in ((-5, 1.3), (-1.8, 1.1), (1.2, 1.1))]
    frame = [box([0.3, 5.6, 0.3], [x, 2.8, z], 0.03) for x in (-7, -0.4, 3.4) for z in (-4.2, 4.6)] + [box([11, 0.35, 0.3], [-1.8, 5.6, z], 0.03) for z in (-4.2, 4.6)] + [box([0.3, 0.35, 9], [x, 5.6, 0.2], 0.03) for x in (-7, -0.4, 3.4)]
    runs = [pipe([[-7.4, 5.95 + 0.3 * (i % 2), -3.6 + 0.85 * i], [3.8, 5.95 + 0.3 * (i % 2), -3.6 + 0.85 * i]], 0.14 + 0.05 * (i % 3), 12, 2) for i in range(9)]
    stacks = [{"type": "lathe", "segments": 24, "at": [x, 0, 3.6], "profile": [[0, 0], [0.55, 0], [0.55, h], [0.65, h], [0.65, h + 0.3], [0, h + 0.3]]} for x, h in ((-5.6, 10.5), (-3.9, 12.0))]

    def corners(t):
        half = 1.2 - 0.7 * t
        return [[31.0 * t, half, half], [31.0 * t, half, -half], [31.0 * t, -half, -half], [31.0 * t, -half, half]]

    boom = lattice(corners, [i / 12 for i in range(13)], 0.10, 0.05) + [pipe([[0, 0, 0], [32.5, 0, 0]], 0.2, 12, 2)]
    lamps = [box([0.3, 0.3, 0.3], [x, 5.2, z], 0.05) for x in (-7, -0.4, 3.4) for z in (-4.45, 4.85)]
    return recipe("process", [part("vessels", "hull_white", *vessels), part("frame", "hull_yellow", *frame), part("runs", "grey", *runs), part("stacks", "hull_dark", *stacks),
                              part("lamps", "flood", *lamps)], 1024, 4), recipe("flare_boom", [part("boom", "hull_red", *boom, rotate=[0, 0, 38])], 512, 2)


def recipes():
    made = [derrick(), quarters(), crane(), *process()]
    return {recipe_["name"]: recipe_ for recipe_ in made}


def flare_tip(foot, turn):
    """Where the boom ends when it stands at `foot`, turned by `turn` degrees around y."""
    up, around_y = math.radians(38), math.radians(turn)
    out = 32.6 * math.cos(up)
    return [foot[0] + out * math.cos(around_y), foot[1] + 32.6 * math.sin(up), foot[2] - out * math.sin(around_y)]

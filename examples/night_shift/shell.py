"""Recipes of the pump room itself: walls, ceiling, floor, window, door and the pipes along them.
A wall is made looking to +z with its surface at z = 0 and its middle at x = 0."""
from forms import disc, handwheel, lying, recipe
from parts import box, part, pipe, ring

LENGTH, DEPTH, HEIGHT = 7.2, 4.8, 2.9                    # inside, metres: x, z, y
ROWS = (0.0, 1.05, 2.05, HEIGHT)
WINDOW = {"middle": -0.95, "low": 1.22, "width": 1.25, "height": 0.86}       # `middle` along the east wall


def lines(length, spacing, hole):
    count = max(1, round(length / spacing))
    grid = {round(-length / 2 + length * i / count, 4) for i in range(count + 1)}
    if hole:
        edges = [hole["middle"] - hole["width"] / 2, hole["middle"] + hole["width"] / 2]
        grid = {x for x in grid if all(abs(x - e) > 0.25 for e in edges) and not edges[0] < x < edges[1]} | set(edges)
    return sorted(grid)


def wall(name, length, hole=None):
    columns = lines(length, 1.2, hole)
    rows = sorted(set(ROWS) - {2.05} | {hole["low"], hole["low"] + hole["height"]}) if hole else list(ROWS)
    low, high, backing, ribs = [], [], [], []
    for x0, x1 in zip(columns, columns[1:]):
        for y0, y1 in zip(rows, rows[1:]):
            middle = [(x0 + x1) / 2, (y0 + y1) / 2]
            if hole and abs(middle[0] - hole["middle"]) < 0.01 and hole["low"] <= y0 < hole["low"] + hole["height"]:
                continue
            (low if y1 <= 1.06 else high).append(box([x1 - x0 - 0.008, y1 - y0 - 0.008, 0.03], [*middle, -0.015], 0.005))
            backing.append(box([x1 - x0 - 0.002, y1 - y0 - 0.002, 0.1], [*middle, -0.08], 0.001))
    for x in columns:
        ribs.append(box([0.08, HEIGHT, 0.085], [x, HEIGHT / 2, 0.03], 0.008))
        ribs.append(box([0.14, HEIGHT, 0.014], [x, HEIGHT / 2, 0.075], 0.004))
    ribs += [box([length, 0.10, 0.07], [0, y, 0.02], 0.008) for y in (0.05, HEIGHT - 0.05)]
    ribs.append(box([length, 0.035, 0.02], [0, 1.05, 0.005], 0.004) if not hole else box([length, 0.03, 0.015], [0, 1.05, 0.005], 0.004))
    return recipe(name, [part("low", "wall_low", *low), part("high", "wall_high", *high), part("backing", "iron", *backing),
                         part("ribs", "green", *ribs)], 2048)


def ceiling():
    sheets = [box([1.19, 0.04, 1.59], [-3.0 + 1.2 * i, HEIGHT + 0.02, -1.6 + 1.6 * k], 0.004) for i in range(6) for k in range(3)]
    beams = []
    for x in (-2.4, 0, 2.4):
        beams += [box([0.03, 0.2, DEPTH], [x, HEIGHT - 0.10, 0], 0.003), box([0.14, 0.016, DEPTH], [x, HEIGHT - 0.205, 0], 0.004)]
    runs = [(-1.75, 2.58, 0.085, "grey"), (-1.45, 2.60, 0.05, "yellow"), (1.35, 2.56, 0.11, "grey"), (1.72, 2.60, 0.04, "red")]
    pipes = [part("run%d" % i, paint, pipe([[-LENGTH / 2, y, z], [LENGTH / 2, y, z]], r, 20, 3),
                  *[lying(ring(r, r * 1.5, 0, 0.05, 24)) | {"at": [x, y, z]} for x in (-1.6, 0.75, 2.9)])
             for i, (z, y, r, paint) in enumerate(runs)]
    tray = [box([LENGTH, 0.012, 0.3], [0, 2.52, 0.55], 0.002)] + [box([LENGTH, 0.06, 0.01], [0, 2.545, 0.55 + s * 0.15], 0.002) for s in (-1, 1)]
    cables = [pipe([[-3.6 + 0.9 * k, 2.545 + 0.012 * ((i * 7 + k * 5) % 3), 0.45 + 0.045 * i + 0.012 * ((k + i) % 2)] for k in range(9)], 0.013, 8, 40)
              for i in range(5)]
    return recipe("ceiling", [part("sheets", "ceiling", *sheets), part("beams", "green", *beams), *pipes,
                              part("tray", "steel", *tray), part("cables", "cable", *cables)], 2048)


def floor():
    plates = [box([1.196, 0.03, 1.196], [-3.0 + 1.2 * i, -0.015, -1.8 + 1.2 * k], 0.004) for i in range(6) for k in range(4)]
    heads = [disc(0.011, 0, 0.004, (-3.54 + 1.2 * i + dx, 0, -2.34 + 1.2 * k + dz), 6, 0.001)
             for i in range(6) for k in range(4) for dx in (0, 1.08) for dz in (0, 1.08)]
    return recipe("floor", [part("plates", "floor", *plates), part("heads", "steel", *heads)], 2048)


def window():
    w, h = WINDOW["width"], WINDOW["height"]
    glass = box([w, h, 0.012], [0, 0, -0.05], 0.002)
    frame = [box([w + 0.16, 0.09, 0.12], [0, s * (h / 2 + 0.03), 0], 0.012) for s in (-1, 1)]
    frame += [box([0.09, h + 0.16, 0.12], [s * (w / 2 + 0.03), 0, 0], 0.012) for s in (-1, 1)]
    frame += [box([0.045, h, 0.06], [0.0, 0, -0.03], 0.006)]
    seal = [box([w, 0.018, 0.03], [0, s * (h / 2 - 0.012), -0.02], 0.004) for s in (-1, 1)]
    heads = [{**disc(0.014, 0, 0.014, segments=6), "rotate": [90, 0, 0], "at": [x, y, 0.06]}
             for x in (-w / 2 - 0.03, -w / 4, w / 4, w / 2 + 0.03) for y in (-h / 2 - 0.03, h / 2 + 0.03)]
    return recipe("window", [part("glass", "pane", glass), part("frame", "green", *frame), part("seal", "black", *seal),
                             part("heads", "steel", *heads)])


def door():
    """A ship's door with a wheel and six catches."""
    def leaf(w, h, r, depth, z):
        return {"type": "plate", "outline": [[-w / 2, 0, r], [w / 2, 0, r], [w / 2, h, r], [-w / 2, h, r]], "depth": depth, "rim": 0.012, "at": [0, 0.22, z]}

    catches = []
    for y in (0.5, 1.15, 1.8):
        for s in (-1, 1):
            catches += [box([0.17, 0.035, 0.03], [s * 0.42, y, 0.13], 0.008, [0, 0, s * 14]),
                        {**disc(0.03, 0, 0.05), "rotate": [90, 0, 0], "at": [s * 0.47, y, 0.10]}]
    wheel = handwheel(0.17, [0, 1.15, 0.2], False)
    axle = [pipe([[0, 1.15, 0.08], [0, 1.15, 0.2]], 0.022, 12)]
    ribs = [box([0.66, 0.05, 0.02], [0, y, 0.10], 0.006) for y in (0.75, 1.55)]
    return recipe("door", [part("frame", "iron", leaf(1.08, 2.0, 0.26, 0.06, 0.0)), part("leaf", "grey", leaf(0.9, 1.82, 0.2, 0.06, 0.04) | {"at": [0, 0.31, 0.04]}, *ribs),
                           part("catches", "steel", *catches, *axle), part("wheel", "red", *wheel)])


def wall_pipes():
    """Three runs along the north wall with flanges, two valves and the branches down to the floor."""
    half = LENGTH / 2
    runs = [(2.36, 0.17, 0.075, "yellow"), (2.16, 0.15, 0.045, "grey"), (0.42, 0.18, 0.09, "blue")]
    made = []
    for i, (y, z, r, paint) in enumerate(runs):
        collars = [lying(ring(r, r + 0.045, 0, 0.022, 28)) | {"at": [x + d, y, z]} for x in (-2.9 + 0.7 * i, 0.2 - 0.3 * i, 2.7) for d in (0, 0.026)]
        clamps = [box([0.03, 0.03, z], [x, y - r - 0.012, z / 2], 0.004) for x in (-1.8, 0.6, 3.0)]
        made.append(part("run%d" % i, paint, pipe([[-half, y, z], [half, y, z]], r, 24, 3), *collars))
        made.append(part("clamps%d" % i, "iron", *clamps))
    drops = [pipe([[x, 2.16, 0.15], [x, 1.2, 0.15], [x, 0.42, 0.18]], 0.032, 16, 12) for x in (-0.55, 3.05)]
    made.append(part("drops", "grey", *drops))
    valves = [disc(0.062, 1.24, 0.16, (x, 0, 0.15), 20) for x in (-0.55, 3.05)]
    made.append(part("valves", "blue", *valves))
    made.append(part("stems", "steel", *[pipe([[x, 1.32, 0.15], [x, 1.32, 0.32]], 0.012, 10) for x in (-0.55, 3.05)]))
    made.append(part("wheels", "red", *[s for x in (-0.55, 3.05) for s in handwheel(0.10, [x, 1.32, 0.32], False)]))
    return recipe("wall_pipes", made, 2048)


def recipes():
    return {"north": wall("north", LENGTH), "south": wall("south", LENGTH), "west": wall("west", DEPTH),
            "east": wall("east", DEPTH, WINDOW), "ceiling": ceiling(), "floor": floor(), "window": window(), "door": door(),
            "wall_pipes": wall_pipes()}

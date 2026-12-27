"""The coaster "Lawine": its line, and the timber that carries it.

The line is the one kit.ride takes the car along (scripts/coaster.js). Everything is
round timber between two points, one model per stretch between two marks, so that far
stretches are drawn in fewer triangles. Written as recipes, built like any other model."""
import json
import math
import os
import random

# Up on the chain, over the lake, over the roofs of the park, down to the tunnel.
TRACK = [(101, 1.0, -4), (101, 1.4, -14), (101, 16, -48), (99, 30, -80), (88, 32.5, -96), (70, 31, -100), (48, 15, -92),
         (28, 7, -78), (8, 13, -62), (-16, 21, -44), (-40, 17, -22), (-52, 9, 6), (-54, 16, 38), (-50, 22, 74),
         (-30, 18, 104), (0, 9, 112), (30, 13, 104), (48, 8, 80), (52, 3, 52), (52, 1.1, 36), (52, 1.0, 30)]
LIFT = range(1, 4)              # stretches with a chain, a walkway and a handrail
GAUGE, BELOW_CAR = 0.55, 0.50   # half the distance of the rails; how far they lie below the line
TIE, BENT = 0.9, 4.5            # metres from one sleeper, from one trestle to the next
STOREY = 3.6                    # height between two cross beams of a trestle
SPREAD = 0.13                   # how far its legs lean outwards, per metre
LOWEST = 2.2                    # a line lower than this lies on short posts
BANKING, STEEPEST = 7.0, 38     # degrees of lean per degree of turn and metre; the most
BULBS = 1.5                     # metres from bulb to bulb
STRING = 0.93                   # metres from the middle to the wire of the bulbs, just inside the sleeper ends
SPAN = 0.5                      # metres between two samples of the line
BEFORE = 9.0                    # metres of level rail behind the first mark, where the car waits
TRUSS = 1.7                     # depth of the girder where no trestle may stand


def between(i, t):
    """The same curve as kit.ride's."""
    last = len(TRACK) - 1
    a, b, c, d = (TRACK[max(0, min(last, k))] for k in (i - 1, i, i + 1, i + 2))
    return [0.5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t * t
                   + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t ** 3) for k in range(3)]


def line():
    """The whole curve in steps of SPAN: stretch, point, direction, side (to the right), up."""
    fine = [(i, between(i, j / 400)) for i in range(len(TRACK) - 1) for j in range(400)] + [(len(TRACK) - 2, list(TRACK[-1]))]
    x, y, z = TRACK[0]
    points, since = [(0, [x, y, z + BEFORE - k * SPAN]) for k in range(int(BEFORE / SPAN))] + [fine[0]], 0.0
    for (_, a), (i, b) in zip(fine, fine[1:]):
        since += math.dist(a, b)
        if since >= SPAN:
            points.append((i, b))
            since = 0.0
    headings = []
    for k in range(len(points)):
        a, b = points[max(0, k - 1)][1], points[min(len(points) - 1, k + 1)][1]
        headings.append([(q - p) / (math.dist(a, b) or 1) for p, q in zip(a, b)])
    out = []
    for k, (i, p) in enumerate(points):
        near = range(max(0, k - 12), min(len(points) - 1, k + 12))      # evened out over 12 m, a bank does not jump
        turn = sum(math.degrees(headings[n][0] * headings[n + 1][2] - headings[n][2] * headings[n + 1][0]) for n in near) / len(near) / SPAN
        lean = math.radians(max(-STEEPEST, min(STEEPEST, turn * BANKING)))
        x, y, z = headings[k]
        flat = math.hypot(x, z)
        level, over = [-z / flat, 0, x / flat], [-x * y / flat, flat, -z * y / flat]
        side = [math.cos(lean) * a - math.sin(lean) * b for a, b in zip(level, over)]
        up = [math.sin(lean) * a + math.cos(lean) * b for a, b in zip(level, over)]
        out.append((i, p, headings[k], side, up))
    return out


def at(sample, right, above):
    _, p, _, side, up = sample
    return [p[k] + right * side[k] + above * up[k] for k in range(3)]


def beam(a, b, thick, sides=5):
    return {"type": "loft", "path": [a, b], "radius": thick, "segments": sides, "rings": 1}


def cable(points, thick, sides=6):
    return {"type": "loft", "path": points, "radius": thick, "segments": sides, "rings": max(1, len(points) - 1)}


class Stretch:
    """The timber between two marks, in metres from its first point."""

    def __init__(self, samples, dice, broken=()):
        self.samples, self.dice = samples, dice
        self.broken = broken                    # ids of the samples where rails, stringers and sleepers are gone
        self.wood, self.iron, self.snow, self.bulbs = [], [], [], []

    def every(self, metres):
        return self.samples[::max(1, round(metres / SPAN))]

    def rails(self, after):
        for run in self.whole_runs(self.samples[::2] + [after]):
            for side in (-GAUGE, GAUGE):
                self.iron.append(cable([at(s, side, -BELOW_CAR) for s in run], 0.045, 7))
                self.wood.append(cable([at(s, side, -BELOW_CAR - 0.15) for s in run], 0.095, 6))
        for sample in self.every(TIE):
            if id(sample) in self.broken:
                continue
            self.wood.append(beam(at(sample, -0.95, -BELOW_CAR - 0.30), at(sample, 0.95, -BELOW_CAR - 0.30), 0.065, 5))
        for start in range(2, len(self.samples) - 8, 9):
            if self.dice.random() < 0.55 and abs(self.samples[start][3][1]) < 0.35:
                heap = [at(s, self.dice.uniform(-0.1, 0.1), -BELOW_CAR - 0.21) for s in self.samples[start:start + 6]]
                self.snow.append({"type": "loft", "path": heap, "radius": [[0, 0.02, 0.01], [0.3, 0.33, 0.07], [0.7, 0.28, 0.06], [1, 0.02, 0.01]],
                                  "segments": 8, "rings": 10})

    def whole_runs(self, samples):
        """The pieces of a run that the break left; one piece where nothing is broken."""
        runs = [[]]
        for sample in samples:
            if id(sample) in self.broken:
                runs.append([])
            else:
                runs[-1].append(sample)
        return [run for run in runs if len(run) > 1]

    def walkway(self, after):
        """Planks and a handrail beside the chain; the winters have taken some of both."""
        run = self.samples[::3] + [after]
        self.iron.append(cable([at(s, 0, -BELOW_CAR - 0.02) for s in run], 0.03, 5))
        for i, sample in enumerate(self.every(0.5)):
            if self.dice.random() < 0.9:
                self.wood.append(beam(at(sample, 0.95, -BELOW_CAR - 0.24), at(sample, 1.75, -BELOW_CAR - 0.24 + self.dice.uniform(-0.02, 0.02)), 0.085, 4))
        posts = self.every(2.0)
        for a, b in zip(posts, posts[1:] + [after]):
            self.wood.append(beam(at(a, 1.75, -BELOW_CAR - 0.35), at(a, 1.75, 0.55), 0.04, 5))
            if self.dice.random() < 0.88:
                self.wood.append(beam(at(a, 1.75, 0.52), at(b, 1.75, 0.52 - (0.7 if self.dice.random() < 0.06 else 0)), 0.032, 5))
            self.wood.append(beam(at(a, 1.75, 0.05), at(b, 1.75, 0.05), 0.025, 4))

    def trestles(self, ground, free):
        """Legs, cross beams and braces below the line. `free(x, z)`: whether timber may stand there."""
        spots = self.every(BENT)
        bents = [self.bent(sample, ground) if free(sample[1][0], sample[1][2]) else None for sample in spots]
        for a, b, start, end in zip(bents, bents[1:], spots, spots[1:]):
            if start[1][1] > LOWEST + 2 and not (free(start[1][0], start[1][2]) and free(end[1][0], end[1][2])):
                self.girder(start, end)
            if not a or not b:
                continue
            for storey in range(1, min(len(a), len(b))):
                for side in (0, 1):
                    self.wood.append(beam(a[storey][side], b[storey][side], 0.07, 4))
                if storey % 2:
                    self.wood.append(beam(a[storey - 1][0], b[storey][0], 0.055, 4))
                    self.wood.append(beam(b[storey - 1][1], a[storey][1], 0.055, 4))

    def girder(self, a, b):
        """Carries the line over what lies below."""
        for side in (-0.75, 0.75):
            high, low = -BELOW_CAR - 0.42, -BELOW_CAR - 0.42 - TRUSS
            self.wood += [beam(at(a, side, low), at(b, side, low), 0.10, 5), beam(at(a, side, high), at(a, side, low), 0.07, 4),
                          beam(at(b, side, high), at(b, side, low), 0.07, 4), beam(at(a, side, high), at(b, side, low), 0.06, 4)]
        self.wood.append(beam(at(a, -0.75, -BELOW_CAR - 0.42 - TRUSS), at(a, 0.75, -BELOW_CAR - 0.42 - TRUSS), 0.07, 4))

    def bent(self, sample, ground):
        """One trestle; answers with the two ends of each of its cross beams, from the top down."""
        _, p, heading, _, _ = sample
        flat = math.hypot(heading[0], heading[2]) or 1
        right = [-heading[2] / flat, heading[0] / flat]
        top, foot = p[1] - BELOW_CAR - 0.42, ground(p[0], p[2]) - 0.4

        def leg(side, y):
            out = side * (0.75 + (top - y) * SPREAD)
            return [p[0] + right[0] * out, y, p[2] + right[1] * out]

        if top - foot < LOWEST:
            for side in (-1, 1):
                self.wood.append(beam(leg(side, foot), leg(side, top), 0.10, 6))
            return None
        storeys = [top] + [top - k * STOREY for k in range(1, int((top - foot - 1.0) / STOREY) + 1)] + [foot]
        for side in (-1, 1):
            self.wood.append(beam(leg(side, foot), leg(side, top), 0.13, 6))
        for high, low in zip(storeys, storeys[1:]):
            self.wood.append(beam(leg(-1.12, high), leg(1.12, high), 0.085, 5))
            self.wood.append(beam(leg(-1, high), leg(1, low), 0.06, 4))
            self.wood.append(beam(leg(1, high), leg(-1, low), 0.06, 4))
        return [(leg(-1, y), leg(1, y)) for y in storeys[:-1]]

    def lights(self, after, dead=0.13):
        """Bulbs standing in sockets on a wire that is stapled along the ends of the sleepers."""
        wire, base = -BELOW_CAR - 0.235, -BELOW_CAR - 0.17
        for side in (-STRING, STRING):
            self.iron.append(cable([at(s, side, wire) for s in self.samples[::2] + [after]], 0.012, 4))
            for sample in self.every(BULBS):
                self.iron.append(beam(at(sample, side, wire), at(sample, side, base), 0.028, 6))
                if self.dice.random() > dead:
                    self.bulbs.append(at(sample, side, base))


BULB = {"type": "lathe", "profile": [[0, -0.01], [0.022, -0.006], [0.032, 0.012], [0.047, 0.037], [0.052, 0.058], [0.047, 0.084], [0.031, 0.104], [0, 0.116]],
        "segments": 12}
PLAIN = {"trestle.daimat": [0.42, 0.39, 0.33], "rail.daimat": [0.12, 0.08, 0.06], "snow.daimat": [0.84, 0.88, 0.93], "bulb": [0.6, 0.56, 0.48]}


def rounded(value):
    if isinstance(value, float):
        return round(value, 3)
    if isinstance(value, dict):
        return {key: rounded(part) for key, part in value.items()}
    return [rounded(part) for part in value] if isinstance(value, (list, tuple)) else value


def write(folder, name, parts, corner, lods):
    parts = [{"name": material.split(".")[0], "material": material, "shapes": shapes, "at": [-c for c in corner], **more}
             for material, shapes, more in parts if shapes]
    recipe = {"name": name, "materials": {p["material"]: {"gradient": [PLAIN[p["material"]]] * 2, "roughness": 0.8} for p in parts},
              "parts": parts, "lods": lods}
    path = os.path.join(folder, name + ".json")
    text = json.dumps(rounded(recipe))
    # an unchanged recipe keeps its age, or its model would be built again
    if not os.path.exists(path) or open(path).read() != text:
        with open(path, "w") as f:
            f.write(text)
    return path[:-len(".json")]


def recipes(folder, ground, free, gap=None):
    """Writes the recipes; answers with (timber, bulbs, where both stand) for each stretch."""
    os.makedirs(folder, exist_ok=True)
    whole, out = line(), []
    broken = {id(s) for s in whole[gap[0]:gap[1]]} if gap else set()
    for i in range(len(TRACK) - 1):
        samples = [s for s in whole if s[0] == i]
        after = next((s for s in whole if s[0] == i + 1), whole[-1])
        stretch = Stretch(samples, random.Random(i), broken)
        stretch.rails(after)
        if i in LIFT:
            stretch.walkway(after)
        stretch.trestles(ground, free)
        stretch.lights(after)
        corner = TRACK[i]
        # a broken stretch is a model of its own: the whole one stays for the other scenes of the project
        name = "coaster_%02d%s" % (i, "_broken" if broken.intersection(map(id, samples)) else "")
        timber = write(folder, name, [("trestle.daimat", stretch.wood, {}), ("rail.daimat", stretch.iron, {}),
                                                    ("snow.daimat", stretch.snow, {})], corner, [0.5, 0.25])
        bulbs = write(folder, "coaster_bulbs_%02d" % i, [("bulb", [BULB], {"copies": stretch.bulbs})], corner, [0.5, 0.2])
        out.append((timber, bulbs, corner))
    return out


def may_stand(x, z):
    """Whether a trestle may stand here: not on a house, a way or where a visitor walks. Numbers of the lake scene."""
    kept = [(-41, -11, 28, 91), (-41, -10, 88, 134), (-52, 0, -22, 31), (-42, -10, -58, -20), (-6, 100, -14, 14), (34, 46, -52, -14)]
    return not any(west < x < east and north < z < south for west, east, north, south in kept)


def build(place, ground, moved=(0.0, 0.0), lights=None, gap=None):
    """Puts the coaster into a scene. `lights`: the group of lamps its bulbs belong to, a mark at the origin; none = they stay dark.
    `gap`: first and last sample of line() where the rails are broken."""
    folder = os.path.join(place.project, "recipes")
    glass = {"parent": lights, "props": {"material": "bulb.daimat"}} if lights else {"props": {"material": "bulb_off.daimat"}}
    for i, (timber, bulbs, (x, y, z)) in enumerate(recipes(folder, ground, may_stand, gap)):
        corner = [x + moved[0], y, z + moved[1]]
        place.model("Coaster%d" % i, timber, corner)
        place.model("CoasterBulbs%d" % i, bulbs, corner, **glass)

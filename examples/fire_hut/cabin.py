"""The recipe of a log cabin that burns (docs/MODELLING.md): walls of whole logs, half
of the roof gone, everything black towards the top. Metres; the front faces +z."""

LOG = 0.14                      # radius
COURSE = 0.25                   # from one log to the next above
HALF_WIDTH, HALF_DEPTH = 2.9, 2.1
OVERHANG = 0.32                 # logs cross at the corners
COURSES = 10
DOOR = (-1.75, -0.80, 2.05)     # from, to, height
WINDOW = (0.55, 1.65, 1.0, 1.75)
EAVE, RIDGE = 2.5, 4.15
EAVE_OUT = 0.55
ROOF_LEFT = -0.9                # planks are left up to here
FORGE = [3.0, 0.42, 0.03]        # what embers send out


def wood(along):
    return {"color": [0.3, 0.2, 0.13], "roughness": 0.85, "layers": [
        {"texture": "TEXTURES/oak.daitex", "along": along, "tile": 0.7, "tint": [0.46, 0.42, 0.38], "relief": 2.5},
        {"color": [0.07, 0.05, 0.04], "strength": 0.5, "mask": {"noise_scale": 0.35, "noise": [0.45, 0.75]}},
        {"color": [0.012, 0.011, 0.011], "roughness": 0.95, "mask": {"height": [1.2, 2.5], "noise_scale": 0.5, "noise": [0.12, 0.45]}},
        {"color": [0.86, 0.9, 0.96], "roughness": 0.9, "raise": 0.02,
         "mask": {"up": [0.55, 0.8], "height": [1.1, 0.6], "noise_scale": 0.3, "noise": [0.3, 0.45]}}]}


def loft(path, radius=LOG, segments=9, rings=8):
    return {"type": "loft", "path": path, "radius": radius, "segments": segments, "rings": rings}


def beam(start, end, thick):
    return loft([start, end], thick, 6, 6)


def rows(height):
    return [LOG + i * COURSE for i in range(COURSES) if LOG + i * COURSE < height]


def front_wall():
    reach = HALF_WIDTH + OVERHANG
    shapes = []
    for y in rows(EAVE):
        stops = [(-reach, reach)]
        for left, right, low, high in ((DOOR[0], DOOR[1], 0, DOOR[2]), (WINDOW[0], WINDOW[1], WINDOW[2], WINDOW[3])):
            if low - LOG / 2 < y < high + LOG / 2:
                stops = [piece for a, b in stops for piece in ((a, left), (right, b)) if a <= left and right <= b] or stops
        shapes += [loft([[a, y, HALF_DEPTH], [b, y, HALF_DEPTH]]) for a, b in stops]
    return shapes


def side_walls():
    def reach(y):                               # the top one ends below the roof
        return HALF_DEPTH + (OVERHANG if y < EAVE - 0.4 else -0.1)

    shapes = [loft([[x, y + COURSE / 2, -reach(y)], [x, y + COURSE / 2, reach(y)]])
              for x in (-HALF_WIDTH, HALF_WIDTH) for y in rows(EAVE)]
    y = EAVE + LOG
    while y < RIDGE - 0.25:                     # the gables get narrower
        half = HALF_DEPTH * (RIDGE - y) / (RIDGE - EAVE)
        shapes += [loft([[x, y, -half], [x, y, half]]) for x in ((-HALF_WIDTH, HALF_WIDTH) if y < 3.1 else (-HALF_WIDTH,))]
        y += COURSE
    return shapes


def slope(x, side, lift=0.0):
    """From the eave to the ridge; `side` is the one of z."""
    fall = (RIDGE - EAVE) / HALF_DEPTH
    return [x, EAVE - fall * EAVE_OUT + lift, side * (HALF_DEPTH + EAVE_OUT)], [x, RIDGE + lift, 0]


def part_way(start, end, share):
    return [a + (b - a) * share for a, b in zip(start, end)]


def rafters():
    shapes = [beam([-HALF_WIDTH - 0.5, RIDGE, 0], [1.4, RIDGE - 0.05, 0], 0.11)]
    burnt = {0.5: 0.8, 1.2: 1.0, 1.9: 0.55, 2.6: 0.75}      # how far up each still reaches
    for x in (-2.9, -2.2, -1.5, -0.8, -0.1, *burnt):
        for side in (-1, 1):
            start, end = slope(x, side)
            shapes.append(beam(start, part_way(start, end, burnt.get(x, 1.0) * (1 if side > 0 else 0.85)), 0.065))
    return shapes


def planks():
    """Lying across the rafters, the upper ones shorter: the fire ate from the ridge."""
    shapes, count = [], 13
    for side in (-1, 1):
        for i in range(count):
            share = (i + 0.5) / count
            start, end = slope(0, side, 0.1)
            _, y, z = part_way(start, end, share)
            right = ROOF_LEFT + 0.9 * (1 - share) + 0.35 * ((i * 7) % 5 - 2) / 2
            tilt = 38.2 * side
            left = -HALF_WIDTH - 0.55
            shapes.append({"type": "box", "size": [right - left, 0.03, 0.205], "at": [(left + right) / 2, y, z], "rotate": [tilt, 0, 0]})
    return shapes


def embers():
    """Thin veins in the wood that is burning."""
    shapes = []
    for x in (-0.1, 0.5, 1.2, 1.9, 2.6):
        for side in (-1, 1):
            start, end = slope(x, side, -0.05)
            shapes.append(beam(part_way(start, end, 0.18), part_way(start, end, 0.5), 0.016))
    shapes += [beam([-0.4, y, HALF_DEPTH - LOG], [2.6, y, HALF_DEPTH - LOG], 0.018) for y in rows(EAVE)[4:]]
    shapes += [beam([a, y, HALF_DEPTH + 0.05], [b, y, HALF_DEPTH + 0.05], 0.02)
               for a, b, y in ((0.2, 1.5, EAVE - 0.24), (1.0, 2.5, EAVE - 0.49), (-0.6, 0.5, EAVE - 0.49))]
    return shapes


def recipe(textures):
    across, deep = wood("x"), wood("z")
    for material in (across, deep):
        material["layers"][0]["texture"] = material["layers"][0]["texture"].replace("TEXTURES", textures)
    rough = [{"pattern": "fbm", "scale": 0.5, "amount": 0.02, "octaves": 3, "seed": 4}]
    frame = [{"type": "box", "size": size, "at": at} for size, at in (
        ([0.09, 2.1, 0.34], [DOOR[0], 1.05, HALF_DEPTH]), ([0.09, 2.1, 0.34], [DOOR[1], 1.05, HALF_DEPTH]),
        ([1.13, 0.09, 0.34], [(DOOR[0] + DOOR[1]) / 2, 2.09, HALF_DEPTH]),
        ([0.07, 0.83, 0.34], [WINDOW[0], 1.375, HALF_DEPTH]), ([0.07, 0.83, 0.34], [WINDOW[1], 1.375, HALF_DEPTH]),
        ([1.2, 0.07, 0.38], [1.1, 0.98, HALF_DEPTH]), ([1.2, 0.07, 0.34], [1.1, 1.77, HALF_DEPTH]),
        ([0.045, 0.75, 0.05], [1.1, 1.375, HALF_DEPTH]), ([1.05, 0.045, 0.05], [1.1, 1.4, HALF_DEPTH]))]
    back = [loft([[-HALF_WIDTH - OVERHANG, y, -HALF_DEPTH], [HALF_WIDTH + OVERHANG, y, -HALF_DEPTH]]) for y in rows(EAVE)]
    return {
        "name": "log_cabin",
        "materials": {
            "across": across, "deep": deep,
            "char": {"color": [0.018, 0.016, 0.015], "roughness": 0.95, "layers": [
                {"texture": "bark", "tile": 0.5, "tint": [0.10, 0.095, 0.09], "relief": 1.5}]},
            "roof": {"color": [0.1, 0.09, 0.08], "roughness": 0.9, "layers": [
                {"texture": textures + "/oak.daitex", "along": "x", "tile": 0.9, "tint": [0.2, 0.17, 0.15]},
                {"color": [0.86, 0.9, 0.96], "roughness": 0.9, "raise": 0.03,
                 "mask": {"up": [0.3, 0.6], "within": [[-4, 2, -3], [-2.3, 4.1, 3]], "soft": 0.7, "noise_scale": 0.6, "noise": [0.25, 0.4]}}]},
            "stone": {"layers": [{"texture": textures + "/stone.daitex", "tint": [0.5, 0.48, 0.46]},
                                 {"color": [0.02, 0.02, 0.02], "strength": 0.8, "mask": {"height": [3.5, 5.2], "noise_scale": 0.5}}]},
            "ember": {"gradient": [[0.1, 0.03, 0.01], [0.1, 0.03, 0.01]], "along": "y", "emissive": FORGE, "roughness": 0.9}},
        "parts": [
            {"name": "front", "material": "across", "shapes": front_wall(), "displace": rough},
            {"name": "back", "material": "across", "shapes": back, "displace": rough},
            {"name": "sides", "material": "deep", "shapes": side_walls(), "displace": rough},
            {"name": "frames", "material": "across", "shapes": frame},
            {"name": "rafters", "material": "char", "shapes": rafters(), "displace": rough},
            {"name": "planks", "material": "roof", "shapes": planks()},
            {"name": "fallen", "material": "char", "displace": rough, "shapes": [
                beam([-0.3, 0.15, 1.2], [2.2, 1.9, -0.6], 0.09), beam([1.9, 0.1, 3.3], [2.7, 1.5, 2.2], 0.075),
                beam([0.9, 0.06, 3.0], [2.3, 0.1, 3.5], 0.07)]},
            {"name": "embers", "material": "ember", "shapes": embers(), "displace": [
                {"pattern": "fbm", "scale": 0.12, "amount": 0.028, "octaves": 3, "seed": 9}]},
            {"name": "chimney", "material": "stone", "shape": {"type": "box", "size": [0.8, 5.1, 0.9], "at": [-3.35, 2.55, 0]},
             "displace": [{"pattern": "cells", "scale": 0.35, "amount": 0.04, "seed": 2}]}],
        "bake": {"size": 2048, "ao_rays": 24}}


def stump():
    """What the television stands on, sawn off level, snow on its shoulder."""
    return {
        "name": "stump",
        "materials": {
            "bark": {"layers": [
                {"texture": "bark", "along": "y", "tile": 0.5, "tint": [0.75, 0.7, 0.65], "relief": 1.5},
                {"color": [0.36, 0.26, 0.17], "roughness": 0.8, "mask": {"up": [0.8, 0.95]}},
                {"color": [0.86, 0.9, 0.96], "roughness": 0.9, "raise": 0.02,
                 "mask": {"height": [0.16, 0.02], "noise_scale": 0.15, "noise": [0.2, 0.5]}}]}},
        "parts": [
            {"name": "trunk", "material": "bark", "displace": [
                {"pattern": "fbm", "scale": 0.3, "amount": 0.02, "octaves": 3, "seed": 6}],
             "shape": {"type": "lathe", "segments": 40, "profile": [
                 [0, -0.1], [0.45, -0.1], [0.40, 0.02], [0.345, 0.14], [0.33, 0.42], [0.31, 0.45], [0, 0.45]]}}],
        "bake": {"size": 1024, "ao_rays": 16}}

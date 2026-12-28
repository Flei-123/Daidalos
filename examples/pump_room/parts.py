"""The recipes (docs/MODELLING.md) of the pump room."""
import math

BORE, GLASS, COLUMN_HEIGHT = 0.52, 0.045, 3.4            # metres: inner radius and wall of the tube
GAUGE, GAUGE_BORE, GAUGE_HEIGHT = [0.0, 0.62, 0.98], 0.075, 1.5
WALL_Z = -1.6
ROOM = 7.0


def painted(color, *weathered):
    return {"color": color, "roughness": 0.5, "metallic": 0.0, "weathered": list(weathered)}


def aged(kind, amount, seed=1, size=1.0):
    return {"with": kind, "amount": amount, "seed": seed, "size": size}


MATERIALS = {
    "white": painted([0.52, 0.53, 0.48], aged("rust", 0.75)),
    "green": painted([0.075, 0.13, 0.115], aged("rust", 0.7, 2), aged("oil", 0.4, 3)),
    "yellow": painted([0.60, 0.33, 0.03], aged("rust", 0.6, 5, 0.7), aged("oil", 0.4, 6, 0.7)),
    "floor": painted([0.24, 0.255, 0.24], aged("rust", 0.8, 7), aged("oil", 0.8, 8), aged("wet", 0.5, 9)),
    "steel": {"color": [0.36, 0.36, 0.36], "roughness": 0.42, "metallic": 0.9, "weathered": [aged("rust", 0.6, 4, 0.4)]},
    "glass": {"gradient": [[0.962, 0.985, 0.972], [0.962, 0.985, 0.972]], "roughness": 0.05, "transparency": 0.97,
              "thickness": 0.045, "refraction": 1.5},
    "pane": {"gradient": [[0.95, 0.98, 0.965], [0.95, 0.98, 0.965]], "roughness": 0.05, "transparency": 0.97,
             "thickness": 0.012, "refraction": 1.5},
}


def around(radius, degrees, y=0.0):
    a = math.radians(degrees)
    return [round(radius * math.cos(a), 4), round(y, 4), round(radius * math.sin(a), 4)]


def box(size, at, bevel=0.008, rotate=None):
    shape = {"type": "box", "size": size, "at": at, "modifiers": [{"type": "bevel", "width": bevel, "segments": 2}]}
    return {**shape, "rotate": rotate} if rotate else shape


def pipe(path, radius, segments=14, rings=2):
    return {"type": "loft", "path": path, "radius": radius, "segments": segments, "rings": rings}


def ring(inner, outer, y, height, segments=64, bevel=0.012):
    b = bevel
    return {"type": "lathe", "closed": True, "segments": segments, "at": [0, y, 0],
            "profile": [[inner, 0], [outer - b, 0], [outer, b], [outer, height - b], [outer - b, height], [inner, height]]}


def bolts(name, radius, y, count, size, height):
    """Hexagon heads on a circle."""
    head = {"type": "lathe", "segments": 6, "profile": [[0, 0], [size, 0], [size, height * 0.8], [size * 0.8, height], [0, height]]}
    return {"name": name, "material": "steel", "shape": head, "copies": [around(radius, 360 * i / count, y) for i in range(count)]}


def part(name, material, *shapes, **more):
    return {"name": name, "material": material, "shapes": list(shapes), **more}


def recipe(name, parts, texture=1024, rays=16):
    used = {p["material"] for p in parts}
    return {"name": name, "materials": {k: v for k, v in MATERIALS.items() if k in used}, "parts": parts,
            "bake": {"size": texture, "ao_rays": rays}}


def column():
    outer = BORE + GLASS
    flanges, heads = [], []
    for i, y in enumerate((0.0, 1.62, COLUMN_HEIGHT - 0.22)):
        flanges += [ring(outer - 0.01, outer + 0.13, y, 0.09), ring(outer - 0.01, outer + 0.13, y + 0.105, 0.09)]
        heads += [bolts("bolts%d" % i, outer + 0.075, y + 0.19, 16, 0.021, 0.026)]
    collars = [ring(outer + 0.002, outer + 0.035, y, 0.10) for y in (0.20, 1.50, 1.82, COLUMN_HEIGHT - 0.34)]
    tube = {"type": "lathe", "closed": True, "segments": 96,
            "profile": [[BORE, 0.02], [outer, 0.02], [outer, COLUMN_HEIGHT], [BORE, COLUMN_HEIGHT]]}
    top = {"type": "lathe", "segments": 64, "at": [0, COLUMN_HEIGHT, 0],
           "profile": [[0, 0], [outer + 0.13, 0], [outer + 0.13, 0.12], [outer - 0.05, 0.2], [0.3, 0.42], [0.3, 0.9], [0, 0.9]]}
    rods = [pipe([around(outer + 0.075, a, 0), around(outer + 0.075, a, COLUMN_HEIGHT)], 0.014, 10) for a in (45, 135, 225, 315)]
    return recipe("column", [part("tube", "glass", tube), part("flanges", "green", *flanges), part("collars", "yellow", *collars),
                            part("head", "green", top), part("rods", "steel", *rods)] + heads, 2048)


def tank():
    r, low, high = 0.92, 0.32, 2.35
    body = {"type": "lathe", "segments": 96,
            "profile": [[0, low - 0.14], [r - 0.25, low - 0.10], [r - 0.05, low], [r, low + 0.07], [r, high - 0.07], [r - 0.05, high],
                        [r - 0.25, high + 0.10], [0.2, high + 0.17], [0, high + 0.17]]}
    seams = [ring(r - 0.02, r + 0.011, y, 0.022, 96, 0.006) for y in (0.95, 1.62)]
    hoops = [ring(r - 0.01, r + 0.03, y, 0.09, 96) for y in (0.42, 2.12)]
    legs = [box([0.12, 0.42, 0.12], around(r - 0.18, a, 0.21), 0.01, [0, -a, 0]) for a in (45, 135, 225, 315)]
    feet = [box([0.24, 0.03, 0.24], around(r - 0.18, a, 0.015), 0.006, [0, -a, 0]) for a in (45, 135, 225, 315)]
    x, y, z = GAUGE
    glass = {"type": "lathe", "closed": True, "segments": 48, "at": [x, y, z],
             "profile": [[GAUGE_BORE, 0], [GAUGE_BORE + 0.012, 0], [GAUGE_BORE + 0.012, GAUGE_HEIGHT], [GAUGE_BORE, GAUGE_HEIGHT]]}
    caps = [{"type": "lathe", "segments": 32, "at": [x, y + at, z], "profile": [[0, 0], [0.105, 0], [0.115, 0.01], [0.115, 0.08], [0.105, 0.09], [0, 0.09]]}
            for at in (-0.08, GAUGE_HEIGHT - 0.01)]
    arms = [pipe([[x, y + at, z], [x, y + at, z - 0.18]], 0.035, 16) for at in (-0.035, GAUGE_HEIGHT + 0.035)]
    outlet = [pipe([[0, high + 0.1, 0], [0, high + 0.55, 0], [-0.25, high + 0.75, 0], [-1.2, high + 0.8, 0]], 0.09, 24, 24)]
    return recipe("tank", [part("body", "white", body, *seams), part("hoops", "green", *hoops), part("legs", "green", *legs, *feet),
                           part("gauge", "glass", glass), part("caps", "steel", *caps, *arms), part("outlet", "yellow", *outlet)], 2048)


def wall():
    half = ROOM / 2
    plates = [box([1.16, 1.56, 0.03], [-half + 0.58 + 1.17 * i, 0.79 + 1.57 * k, WALL_Z - 0.015], 0.006) for i in range(6) for k in range(2)]
    ribs = [box([0.09, 3.2, 0.10], [-half + 1.17 * i, 1.6, WALL_Z + 0.03], 0.01) for i in range(7)]
    rail = [box([ROOM, 0.12, 0.09], [0, y, WALL_Z + 0.03], 0.01) for y in (0.06, 3.16)]
    pipes = [pipe([[-half, 2.72 + 0.17 * k, WALL_Z + 0.16], [half, 2.72 + 0.17 * k, WALL_Z + 0.16]], 0.05 + 0.02 * k, 20, 2) for k in range(2)]
    return recipe("wall", [part("plates", "white", *plates), part("ribs", "green", *ribs, *rail), part("pipes", "yellow", *pipes)], 2048)


def floor():
    slabs = [box([1.15, 0.05, 1.15], [-2.9 + 1.16 * i, -0.025, -1.0 + 1.16 * k], 0.008) for i in range(6) for k in range(5)]
    return recipe("floor", [part("slabs", "floor", *slabs)], 2048)


def pane():
    """A small screen on a post, for what cracks and water do to glass."""
    w, h, y = 0.62, 0.62, 1.05
    glass = box([w, h, 0.012], [0, y, 0], 0.002)
    frame = [box([w + 0.06, 0.035, 0.05], [0, y + s * (h / 2 + 0.015), 0]) for s in (-1, 1)]
    frame += [box([0.035, h + 0.06, 0.05], [s * (w / 2 + 0.015), y, 0]) for s in (-1, 1)]
    post = [pipe([[0, 0, 0], [0, y - h / 2, 0]], 0.022, 16), box([0.3, 0.02, 0.22], [0, 0.01, 0], 0.006)]
    return recipe("pane", [part("glass", "pane", glass), part("frame", "steel", *frame, *post)], 512)


def recipes():
    return {"column": column(), "tank": tank(), "wall": wall(), "floor": floor(), "pane": pane()}

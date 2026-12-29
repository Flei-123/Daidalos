"""What the recipes of this film share: its paints and metals, and a few shapes on top of
those of examples/pump_room/parts.py."""
import math

from parts import aged, box, painted, pipe

LIBRARY = "../assets/library/"                          # seen from project/recipes
BOARDS = "../../../models/park_kit/textures/old_boards.daitex"


def glowing(color, strength):
    return {"gradient": [color, color], "roughness": 0.3, "emissive": [round(c * strength, 4) for c in color]}


MATERIALS = {
    "wall_low": painted([0.045, 0.085, 0.080], aged("rust", 0.55, 2), aged("wet", 0.5, 12)),
    "wall_high": painted([0.21, 0.235, 0.20], aged("rust", 0.5, 5), aged("wet", 0.35, 14)),
    "ceiling": painted([0.15, 0.155, 0.14], aged("rust", 0.7, 6), aged("oil", 0.3, 7)),
    "green": painted([0.060, 0.115, 0.10], aged("rust", 0.7, 2, 0.7), aged("oil", 0.4, 3, 0.7)),
    "blue": painted([0.035, 0.075, 0.12], aged("rust", 0.55, 4, 0.5), aged("oil", 0.6, 9, 0.6)),
    "yellow": painted([0.60, 0.33, 0.03], aged("rust", 0.6, 5, 0.5), aged("oil", 0.4, 6, 0.5)),
    "red": painted([0.42, 0.035, 0.022], aged("rust", 0.5, 8, 0.4), aged("oil", 0.3, 4, 0.4)),
    "grey": painted([0.20, 0.215, 0.21], aged("rust", 0.6, 11, 0.6), aged("oil", 0.3, 13, 0.6)),
    "steel": {"color": [0.36, 0.36, 0.36], "roughness": 0.38, "metallic": 0.9, "weathered": [aged("rust", 0.55, 4, 0.4)]},
    "iron": {"color": [0.075, 0.078, 0.08], "roughness": 0.45, "metallic": 0.75, "weathered": [aged("rust", 0.5, 3, 0.3)]},
    "brass": {"color": [0.55, 0.36, 0.12], "roughness": 0.35, "metallic": 0.9, "weathered": [aged("oil", 0.4, 2, 0.3)]},
    "floor": {"layers": [{"texture": LIBRARY + "ambientcg/DiamondPlate008C/DiamondPlate008C.daitex", "tint": [0.42, 0.43, 0.42]}],
              "weathered": [aged("rust", 0.75, 7), aged("oil", 0.8, 8), aged("wet", 0.9, 9)]},
    "wood": {"layers": [{"texture": BOARDS, "tint": [0.55, 0.45, 0.36]}], "weathered": [aged("oil", 0.7, 5, 0.6)]},
    "cable": {"color": [0.018, 0.018, 0.02], "roughness": 0.55, "metallic": 0},
    "cloth": {"layers": [{"texture": "../../../models/textures/linen.daitex", "tint": [0.30, 0.085, 0.05]}], "weathered": [aged("oil", 0.8, 5, 0.3)]},
    "paper": {"gradient": [[0.62, 0.58, 0.47], [0.62, 0.58, 0.47]], "roughness": 0.8},
    "enamel": {"gradient": [[0.55, 0.56, 0.52], [0.55, 0.56, 0.52]], "roughness": 0.18},
    "dial": {"gradient": [[0.72, 0.70, 0.60], [0.72, 0.70, 0.60]], "roughness": 0.35},
    "black": {"gradient": [[0.012, 0.012, 0.012], [0.012, 0.012, 0.012]], "roughness": 0.4},
    "needle": {"gradient": [[0.55, 0.03, 0.02], [0.55, 0.03, 0.02]], "roughness": 0.4},
    "bulb": glowing([1.0, 0.62, 0.30], 9),
    "bulb_red": glowing([1.0, 0.05, 0.02], 7),
    "lit_green": glowing([0.10, 1.0, 0.25], 2.2),
    "lit_amber": glowing([1.0, 0.42, 0.05], 2.6),
    "glass": {"gradient": [[0.955, 0.982, 0.968], [0.955, 0.982, 0.968]], "roughness": 0.03, "transparency": 0.97,
              "thickness": 0.028, "refraction": 1.5},
    "pane": {"gradient": [[0.90, 0.95, 0.94], [0.90, 0.95, 0.94]], "roughness": 0.04, "transparency": 0.96,
             "thickness": 0.012, "refraction": 1.5},
}


def recipe(name, parts, texture=1024, rays=12):
    used = {shape.get("material", p["material"]) for p in parts for shape in p.get("shapes", [p.get("shape")])}
    used |= {p["material"] for p in parts}
    return {"name": name, "materials": {k: MATERIALS[k] for k in sorted(used)}, "parts": parts,
            "bake": {"size": texture, "ao_rays": rays}}


def disc(radius, y, height, at=(0, 0, 0), segments=32, bevel=0.006):
    """A round body standing on y, closed at both ends."""
    b = min(bevel, height / 3, radius / 3)
    return {"type": "lathe", "segments": segments, "at": [at[0], at[1] + y, at[2]],
            "profile": [[0, 0], [radius - b, 0], [radius, b], [radius, height - b], [radius - b, height], [0, height]]}


def lying(shape, along="x"):
    """A shape made around y, laid down along x or z."""
    return {**shape, "rotate": [0, 0, -90] if along == "x" else [90, 0, 0]}


def hoop(radius, thick, at=(0, 0, 0), flat=True, points=16, segments=8):
    """A closed ring; flat: level, otherwise upright and seen from +z."""
    path = []
    for i in range(points):
        a = 2 * math.pi * i / points
        u, v = radius * math.cos(a), radius * math.sin(a)
        path.append([round(at[0] + u, 4), round(at[1] + (0 if flat else v), 4), round(at[2] + (v if flat else 0), 4)])
    return {"type": "loft", "path": path, "radius": thick, "segments": segments, "rings": points * 3, "closed": True}


def handwheel(radius, at, flat=True, spokes=5):
    """A valve wheel with its spokes and hub."""
    shapes = [hoop(radius, radius * 0.11, at, flat)]
    for i in range(spokes):
        a = 2 * math.pi * i / spokes
        u, v = radius * math.cos(a), radius * math.sin(a)
        end = [at[0] + u, at[1] + (0 if flat else v), at[2] + (v if flat else 0)]
        shapes.append(pipe([list(at), [round(c, 4) for c in end]], radius * 0.07, 8))
    hub = disc(radius * 0.22, -radius * 0.15, radius * 0.3, at if flat else (0, 0, 0), 16)
    return shapes + [hub if flat else {**hub, "rotate": [90, 0, 0], "at": list(at)}]


def gauge(at, radius, turn):
    """A dial that looks to +z with its needle turned by `turn` degrees: (dial shapes, dark shapes, needle)."""
    x, y, z = at
    case = {**disc(radius * 1.12, 0, 0.045, segments=40), "at": [x, y, z], "rotate": [90, 0, 0]}
    face = {**disc(radius, 0, 0.004, segments=40, bevel=0.001), "at": [x, y, z + 0.045], "rotate": [90, 0, 0]}
    marks = []
    for i in range(11):
        a = math.radians(225 - 27 * i)
        marks.append(box([radius * 0.16, radius * 0.045, 0.002], [x + radius * 0.82 * math.cos(a), y + radius * 0.82 * math.sin(a), z + 0.050],
                         0.0005, [0, 0, math.degrees(a)]))
    a = math.radians(turn)
    needle = box([radius * 0.8, radius * 0.05, 0.003], [x + radius * 0.3 * math.cos(a), y + radius * 0.3 * math.sin(a), z + 0.053], 0.0005, [0, 0, turn])
    return case, face, marks, needle

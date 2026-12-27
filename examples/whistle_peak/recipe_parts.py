"""Recipes made up by the scripts: round timber between points, lamp glass, and writing the file."""
import json
import os


def beam(a, b, thick, sides=5):
    return {"type": "loft", "path": [a, b], "radius": thick, "segments": sides, "rings": 1}


def cable(points, thick, sides=6):
    return {"type": "loft", "path": points, "radius": thick, "segments": sides, "rings": max(1, len(points) - 1)}


BULB = {"type": "lathe", "profile": [[0, -0.01], [0.022, -0.006], [0.032, 0.012], [0.047, 0.037], [0.052, 0.058], [0.047, 0.084], [0.031, 0.104], [0, 0.116]],
        "segments": 12}
PLAIN = {"trestle.daimat": [0.42, 0.39, 0.33], "rail.daimat": [0.12, 0.08, 0.06], "snow.daimat": [0.84, 0.88, 0.93], "bulb": [0.6, 0.56, 0.48],
         "paint_red.daimat": [0.36, 0.05, 0.035], "paint_cream.daimat": [0.72, 0.62, 0.42]}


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

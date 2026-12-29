"""What lies on the surfaces of the pump room (docs/DECALS.md): signs drawn here, and marks the engine ships."""
import json
import os

FONT = "../../../../models/fonts/Righteous-Regular.ttf"         # seen from project/assets/marks
SHIPPED = ("blood", "rust_run", "slime_streak", "footprint", "crack", "grime")
YELLOW, BLACK, RED, WHITE = [0.86, 0.60, 0.04], [0.03, 0.03, 0.03], [0.60, 0.05, 0.035], [0.80, 0.79, 0.74]


def patch(name, kind, x, y, width, height, round_=0.02):
    return {"id": name, "type": "patch", "kind": kind,
            "params": {"x": x, "y": y, "width": width, "height": height, "round": round_, "soft": 0.004}}


def words(name, text, x, y, height, leading=1.5):
    return {"id": name, "type": "text", "text": text, "font": FONT, "params": {"x": x, "y": y, "height": height, "leading": leading}}


def sign(name, plate_color, plate, layers):
    """A plate and what is painted on it, bottom up: [(shape, colour)]; scratched and dirty."""
    nodes = [plate, {"id": "under", "type": "const", "rgb": plate_color}]
    last = "under"
    for i, (shape, color) in enumerate(layers):
        nodes += [shape, {"id": "paint%d" % i, "type": "const", "rgb": color},
                  {"id": "with%d" % i, "type": "mix", "in": last, "in_b": "paint%d" % i, "fac": shape["id"]}]
        last = "with%d" % i
    nodes += [
        {"id": "dirt", "type": "noise", "kind": "perlin", "params": {"cells": 5, "octaves": 6, "gain": 0.6, "seed": 3}},
        {"id": "shade", "type": "colorramp", "in": "dirt", "stops": [{"t": 0.3, "rgb": [0.42, 0.33, 0.24]}, {"t": 0.55, "rgb": [1, 1, 1]}]},
        {"id": "dirty", "type": "mix", "kind": "mul", "in": last, "in_b": "shade", "params": {"factor": 0.8}},
        {"id": "chips", "type": "noise", "kind": "perlin", "params": {"cells": 14, "octaves": 5, "gain": 0.65, "seed": 5}},
        {"id": "left", "type": "levels", "in": "chips", "params": {"in_min": 0.29, "in_max": 0.33}},
        {"id": "cover", "type": "mix", "kind": "mul", "in": plate["id"], "in_b": "left", "params": {"factor": 1}},
    ]
    return {"daitex": 1, "name": name, "resolution": 1024, "tiling_m": 0.5, "relief_m": 0.002, "seed": 9, "nodes": nodes,
            "out": {"base_color": "dirty", "opacity": "cover", "roughness": 0.45, "height": "cover"}}


def signs():
    return {
        "warning": sign("High pressure", YELLOW, patch("plate", "triangle", 0.5, 0.5, 0.96, 0.86, 0.05), [
            (patch("rim", "triangle", 0.5, 0.52, 0.84, 0.74, 0.04), BLACK),
            (patch("field", "triangle", 0.5, 0.535, 0.72, 0.63, 0.03), YELLOW),
            (patch("bar", "box", 0.5, 0.53, 0.07, 0.25, 0.03), BLACK),
            (patch("dot", "ellipse", 0.5, 0.735, 0.085, 0.085), BLACK)]),
        "danger": sign("Danger", WHITE, patch("plate", "box", 0.5, 0.5, 0.98, 0.70, 0.04), [
            (patch("head", "box", 0.5, 0.29, 0.92, 0.22, 0.03), RED),
            (words("title", "DANGER", 0.5, 0.29, 0.13), WHITE),
            (words("order", "HIGH PRESSURE\nKEEP HANDS CLEAR", 0.5, 0.61, 0.068, 1.9), BLACK)]),
        "number": sign("Pump 03", BLACK, words("plate", "03", 0.5, 0.5, 0.5), []),
    }


def build(room, shipped=SHIPPED, drawn=None):
    """Bakes them all into materials marks/<name>.daimat; another room names its own."""
    drawn = signs() if drawn is None else drawn
    folder = room.folder("marks")
    for name in shipped:
        path = os.path.join(folder, name + ".daitex")
        if not os.path.exists(path):
            room.order("texture.new", template=name, out=path)
    for name, graph in drawn.items():
        with open(os.path.join(folder, name + ".daitex"), "w") as f:
            json.dump(graph, f, indent=1)
    for name in tuple(shipped) + tuple(drawn):
        room.order("texture.bake", texture=os.path.join(folder, name + ".daitex"), material=os.path.join(folder, name + ".daimat"))


def lay(room, name, mark, at, size, rotation=(0, 0, 0), opacity=1.0, depth=0.1):
    room.add(name, kind="decal", position=at, rotation=list(rotation), size=[size[0], size[1], depth],
             props={"decal.opacity": opacity, "material": "marks/%s.daimat" % mark})

"""Materials, signs and painted lines of the proving ground."""
import json
import math
import os

FONT = "../../../../models/fonts/Righteous-Regular.ttf"         # seen from project/assets/signs
GRID_METRES = 4.0

# name: colour over the grid picture, roughness
COURSE = {
    "base": ([0.13, 0.14, 0.16], 0.92), "ramp": ([1.0, 0.36, 0.05], 0.8), "ramp_landing": ([0.95, 0.93, 0.88], 0.8),
    "pipe": ([0.42, 0.62, 0.78], 0.75), "loop_a": ([1.0, 0.36, 0.05], 0.7), "loop_b": ([0.95, 0.93, 0.88], 0.7),
    "fill": ([0.12, 0.13, 0.15], 0.9), "wall": ([0.75, 0.72, 0.66], 0.9),
}
# name: photographed ground, colour over it, metres per repeat, roughness over it
LANES = {
    "asphalt": ("Asphalt031", [0.8, 0.8, 0.8], 3, 1), "wet": ("Asphalt031", [0.30, 0.32, 0.36], 3, 0.13),
    "gravel": ("Gravel022", [0.95, 0.88, 0.75], 2, 1), "grass": ("Grass004", [1, 1, 1], 2, 1), "sand": ("Ground054", [1, 1, 1], 3, 1),
    "snow": ("Snow010A", [1, 1, 1], 2, 1), "ice": ("Ice001", [0.75, 1.0, 1.25], 5, 0.6),
}
PLAIN = {"log": ([0.16, 0.085, 0.04], 0.85), "line": ([0.85, 0.85, 0.82], 0.6), "stop": ([0.75, 0.04, 0.03], 0.6)}
PLATE, FRAME, INK = [0.02, 0.05, 0.10], [0.95, 0.40, 0.05], [0.95, 0.95, 0.92]


def node(name, kind, inputs=None, **params):
    return dict({"id": name, "type": kind, "params": params}, **(inputs or {}))


def grid():
    """Squares of 4 m, thin lines every metre: speed and distance can be read off the ground."""
    return {"daitex": 1, "name": "grid", "resolution": 1024, "tiling_m": GRID_METRES, "seed": 4, "nodes": [
        node("square", "patch", {"kind": "box"}, x=0.5, y=0.5, width=0.982, height=0.982, round=0),
        node("metres", "brick", rows=4, cols=4, gap=0.03, shift=0, bevel=0),
        node("thin", "levels", {"in": "metres"}, out_min=0.80, out_max=1.0),
        node("thick", "levels", {"in": "square"}, out_min=0.45, out_max=1.0),
        node("lines", "mix", {"kind": "mul", "in": "thin", "in_b": "thick"}, factor=1),
        node("dust", "noise", {"kind": "perlin"}, cells=5, octaves=6, gain=0.62),
        node("worn", "levels", {"in": "dust"}, in_min=0.2, in_max=0.8, out_min=0.86, out_max=1.0),
        node("both", "mix", {"kind": "mul", "in": "lines", "in_b": "worn"}, factor=1),
        dict(node("shown", "colorramp", {"in": "both"}), stops=[{"t": 0, "rgb": [0, 0, 0]}, {"t": 1, "rgb": [1, 1, 1]}])],
        "out": {"base_color": "shown", "roughness": 1.0}}


def words(name, text, y, height):
    return {"id": name, "type": "text", "text": text, "font": FONT, "params": {"x": 0.5, "y": y, "height": height, "leading": 1.5}}


def board(title, note):
    nodes = [node("plate", "patch", {"kind": "box"}, x=0.5, y=0.5, width=0.93, height=0.93, round=0.05),
             {"id": "frame", "type": "const", "rgb": FRAME}, {"id": "field", "type": "const", "rgb": PLATE},
             {"id": "ink", "type": "const", "rgb": INK},
             {"id": "under", "type": "mix", "in": "frame", "in_b": "field", "fac": "plate"},
             words("title", title, 0.36, min(0.19, 1.02 / max(len(line) for line in title.split("\n")))),
             {"id": "titled", "type": "mix", "in": "under", "in_b": "ink", "fac": "title"},
             words("note", note, 0.70, min(0.095, 1.45 / max(len(line) for line in note.split("\n")))),
             {"id": "done", "type": "mix", "in": "titled", "in_b": "frame", "fac": "note"}]
    return {"daitex": 1, "name": "board", "resolution": 512, "tiling_m": 1, "nodes": nodes,
            "out": {"base_color": "done", "roughness": 0.5}}


def number(text):
    return {"daitex": 1, "name": "number", "resolution": 128, "tiling_m": 1, "nodes": [
        words("shape", text, 0.5, 0.5), {"id": "white", "type": "const", "rgb": [0.9, 0.9, 0.87]}],
        "out": {"base_color": "white", "opacity": "shape", "roughness": 0.6}}


def tire_mark():
    """Two darker shoulders and a grained middle; the way runs along the height of the picture."""
    return {"daitex": 1, "name": "tire", "resolution": 256, "tiling_m": 0.5, "seed": 11, "nodes": [
        node("tread", "patch", {"kind": "box"}, x=0.5, y=0.5, width=0.86, height=1.2, round=0, soft=0.1),
        node("grain", "noise", {"kind": "perlin"}, cells=24, cells_y=3, octaves=3, gain=0.6),
        node("streaks", "levels", {"in": "grain"}, in_min=0.25, in_max=0.6, out_min=0.45, out_max=0.95),
        node("cover", "mix", {"kind": "mul", "in": "tread", "in_b": "streaks"}, factor=1),
        {"id": "black", "type": "const", "rgb": [0.012, 0.012, 0.013]}],
        "out": {"base_color": "black", "opacity": "cover", "roughness": 0.75}}


def save(folder, name, text):
    with open(os.path.join(folder, name), "w") as f:
        f.write(text)


def bake(builder, name, graph):
    folder = builder.folder("signs")
    save(folder, name + ".daitex", json.dumps(graph, indent=1))
    builder.order("texture.bake", texture=os.path.join(folder, name + ".daitex"), material=os.path.join(folder, name + ".daimat"))


def materials(builder):
    bake(builder, "grid", grid())
    bake(builder, "tire", tire_mark())
    folder = builder.folder("ground")
    for name, (color, roughness) in COURSE.items():
        save(folder, name + ".daimat", "daidalos-material 1\ncolor %g %g %g\nroughness %g\nbase_color_map signs/grid_basecolor.png\n"
             "triplanar 1\ntriplanar_scale %g\n" % (*color, roughness, GRID_METRES))
    for name, (color, roughness) in PLAIN.items():
        save(folder, name + ".daimat", "daidalos-material 1\ncolor %g %g %g\nroughness %g\n" % (*color, roughness))
    builder.grounds([(name, color, tile, roughness, "ambientcg/" + picture)
                     for name, (picture, color, tile, roughness) in LANES.items()])


def sign(builder, name, title, note, position, yaw=0, size=3.2, under=1.1, gate=0.0):
    """A board on a post, read by whoever drives towards -Z when yaw is 0. `under`: metres free below it;
    `gate`: it hangs from a beam this wide, to be driven through."""
    bake(builder, name, board(title, note))
    x, y, z = position
    plain = {"material": "ground/fill.daimat"}
    turn, middle = math.radians(yaw), y + under + size / 2
    builder.add("Sign_" + name, position=[x, middle, z], size=[size, size, 0.08], rotation=[0, yaw, 0], motion="static", props=plain)
    builder.add("Face_" + name, kind="decal", position=[x + 0.04 * math.sin(turn), middle, z + 0.04 * math.cos(turn)],
                size=[size, size, 0.06], rotation=[0, yaw, 0], props={"material": "signs/%s.daimat" % name})
    if gate:
        builder.add("Beam_" + name, position=[x, y + under, z], size=[gate, 0.16, 0.16], rotation=[0, yaw, 0], motion="static", props=plain)
    for i, aside in enumerate((-gate / 2, gate / 2) if gate else (0,)):
        builder.add("Post%d_%s" % (i, name), position=[x + aside * math.cos(turn), y + under / 2, z - aside * math.sin(turn)],
                    size=[0.14, under + 0.1, 0.14], rotation=[0, yaw, 0], motion="static", props=plain)


def line(builder, name, position, size, yaw=0, material="ground/line.daimat"):
    builder.add(name, kind="decal", position=position, size=[size[0], size[1], 0.3], rotation=[-90, yaw, 0],
                props={"material": material, "decal.opacity": 0.9})

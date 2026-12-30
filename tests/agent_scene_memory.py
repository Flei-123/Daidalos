"""Leaving a scene gives back what only it used (src/game/scene_resources.cpp): rooms that
together hold far more materials than the renderer has are walked through and back again, the
counts return to those of the first visit and nothing turns white. A single scene that really
needs too many says so instead of drawing a white figure.

    DAI=build/dai python3 tests/agent_scene_memory.py <out folder>
"""
import colorsys
import json
import os
import struct
import zlib

ROOMS = 5
MATERIALS_PER_ROOM = 130        # 5 rooms and the shared model: far past the 512 the renderer has
SHARED_MATERIALS = 12
TOO_MANY = 600                  # one model alone past the limit
PICTURES_PER_MODEL = 3
COLUMNS = 13
CELL = 0.3
DAY = "sky=1,1,1 ground=1,1,1 ambient=1.2 fog=0"
COUNTS = ("materials", "textures", "meshes")
PICTURE = dict(width=320, height=180, fov=60, effects="antialias=off", occlusion=False)

HUD = 'function frame() { ui.show(ui.column({ id: "hud", anchor: "top" }, [ui.text({ text: "Room %d" })])); }\n'


def png(shade):
    """8x8 pixels, two tones, no two alike between calls: every one is a texture of its own."""
    rows = b""
    for y in range(8):
        rows += b"\x00" + b"".join(bytes(((255 if (x + y) % 2 else shade),) * 3) for x in range(8))
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 8, 8, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def box(cx, cy, half):
    """Positions, normals, texture places and triangles of a cube."""
    positions, normals, uvs, indices = [], [], [], []
    for axis in range(3):
        for sign in (-1, 1):
            u, v = (axis + 1) % 3, (axis + 2) % 3
            base = len(positions)
            for du, dv in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                p, n = [0.0, 0.0, 0.0], [0.0, 0.0, 0.0]
                p[axis], p[u], p[v], n[axis] = sign * half, du * half, dv * half, sign
                positions.append((p[0] + cx, p[1] + cy, p[2]))
                normals.append(tuple(n))
                uvs.append(((du + 1) / 2, (dv + 1) / 2))
            order = (0, 1, 2, 0, 2, 3) if sign > 0 else (0, 2, 1, 0, 3, 2)
            indices += [base + k for k in order]
    return positions, normals, uvs, indices


def shades(shade):
    return [png(shade - 20 * i) for i in range(PICTURES_PER_MODEL)]


def write_glb(path, colors, pictures):
    """A grid of cubes, one material and one primitive each, the pictures going round."""
    binary, views, accessors, primitives, materials = bytearray(), [], [], [], []

    def view(data):
        views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(data)})
        binary.extend(data)
        binary.extend(b"\0" * (-len(data) % 4))
        return len(views) - 1

    def accessor(values, kind, component, fmt, bounds=False):
        flat = [x for value in values for x in (value if isinstance(value, tuple) else (value,))]
        entry = {"bufferView": view(struct.pack("<%d%s" % (len(flat), fmt), *flat)), "componentType": component,
                 "count": len(values), "type": kind}
        if bounds:
            entry["min"] = [min(v[k] for v in values) for k in range(3)]
            entry["max"] = [max(v[k] for v in values) for k in range(3)]
        accessors.append(entry)
        return len(accessors) - 1

    images = [{"bufferView": view(picture), "mimeType": "image/png"} for picture in pictures]
    rows = (len(colors) + COLUMNS - 1) // COLUMNS
    for i, color in enumerate(colors):
        cx = (i % COLUMNS - (COLUMNS - 1) / 2) * CELL
        cy = (i // COLUMNS - (rows - 1) / 2) * CELL
        positions, normals, uvs, indices = box(cx, cy, CELL * 0.45)
        primitives.append({"attributes": {"POSITION": accessor(positions, "VEC3", 5126, "f", True),
                                          "NORMAL": accessor(normals, "VEC3", 5126, "f"),
                                          "TEXCOORD_0": accessor(uvs, "VEC2", 5126, "f")},
                           "indices": accessor(indices, "SCALAR", 5123, "H"), "material": i})
        materials.append({"name": "m%d" % i, "pbrMetallicRoughness": {
            "baseColorFactor": list(color) + [1.0], "metallicFactor": 0.0, "roughnessFactor": 1.0,
            "baseColorTexture": {"index": i % len(pictures)}}})
    document = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}],
                "nodes": [{"name": "grid", "mesh": 0}], "meshes": [{"primitives": primitives}],
                "materials": materials, "images": images,
                "textures": [{"source": i} for i in range(len(pictures))], "accessors": accessors,
                "bufferViews": views, "buffers": [{"byteLength": len(binary)}]}
    text = json.dumps(document).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(binary)))
        f.write(struct.pack("<I4s", len(text), b"JSON") + text)
        f.write(struct.pack("<I4s", len(binary), b"BIN\0") + binary)


def colors(count, offset):
    return [colorsys.hsv_to_rgb((offset + i * 0.618) % 1.0, 0.95, 0.8) for i in range(count)]


def add_scene(dai, project, name, asset, extra=()):
    target = dict(project=project, scene="scenes/%s.daidalos" % name)
    if name != "main":
        dai.ok("scene.create", **target)
    dai.ok("scene.add", name="World", kind="empty", props={"environment": DAY}, **target)
    dai.ok("scene.add", name="Camera", kind="camera", position=[0, 0, 3.6], look_at=[0, 0, 0], **target)
    dai.ok("scene.add", name="Grid", motion="static", props={"node.asset": asset}, **target)
    for node in extra:
        dai.ok("scene.add", **dict(node, **target))
    return target


def build_rooms(dai, project):
    dai.ok("project.create", path=project)
    assets = os.path.join(project, "assets")
    os.makedirs(assets, exist_ok=True)
    write_glb(os.path.join(assets, "shared.glb"), colors(SHARED_MATERIALS, 0.5), shades(90))
    for room in range(ROOMS):
        write_glb(os.path.join(assets, "room%d.glb" % room), colors(MATERIALS_PER_ROOM, room * 0.13), shades(180 + 7 * room))
        with open(os.path.join(assets, "paint%d.daimat" % room), "w") as f:
            f.write("daidalos-material 1\ncolor %f 0.2 0.1\n" % (0.2 + room * 0.15))
    for room in range(ROOMS):
        name = "main" if room == 0 else "room%d" % room
        target = add_scene(dai, project, name, "room%d.glb" % room, extra=(
            dict(name="Shared", motion="static", props={"node.asset": "shared.glb"}, position=[0, -1.9, 0]),
            dict(name="Painted", size=[0.4, 0.4, 0.4], position=[2.4, 0, 0], motion="static",
                 props={"material": "paint%d.daimat" % room}),
            dict(name="Hud", kind="empty")))
        dai.ok("script.write", path="hud%d.js" % room, source=HUD % room, attach="Hud", **target)


def scene_path(room):
    return "scenes/%s.daidalos" % ("main" if room == 0 else "room%d" % room)


def measured(dai):
    stats = dai.ok("perf", ticks=2)
    return {key: stats.get(key) for key in COUNTS}


def coloured(path, png_samples):
    """How much of the picture is saturated: the figures are, a white one and the sky are not."""
    pixels = png_samples(path, 2)[2]
    return sum(1 for p in pixels if max(p[:3]) - min(p[:3]) > 60) / len(pixels)


def walk_checks(dai, check, tmp, png_samples):
    project = os.path.join(tmp, "Rooms")
    build_rooms(dai, project)
    dai.ok("sim.step", project=project, scene=scene_path(0), ticks=2)
    first = measured(dai)
    check(all(first[key] for key in COUNTS), "perf counts what is in the renderer: %s" % first)
    for room in list(range(1, ROOMS)) + [0]:
        dai.ok("script.eval", code="game.changeScene('%s')" % scene_path(room))
        dai.ok("sim.step", ticks=2)
        now = measured(dai)
        picture = os.path.join(tmp, "room%d.png" % room)
        dai.ok("render.shot", out=picture, **PICTURE)
        share = coloured(picture, png_samples)
        check(share > 0.2, "room %d shows its colours: %.0f %% of the picture" % (room, 100 * share))
    check(now == first, "back in the first room there is as much as at first: %s, was %s" % (now, first))
    errors = dai.ok("state.errors")["errors"]
    check(not errors, "no errors on the way: %s" % errors[:3])


def too_many_checks(dai, check, tmp, png_samples):
    project = os.path.join(tmp, "Flood")
    dai.ok("project.create", path=project)
    assets = os.path.join(project, "assets")
    os.makedirs(assets, exist_ok=True)
    write_glb(os.path.join(assets, "flood.glb"), colors(TOO_MANY, 0.0), shades(180))
    write_glb(os.path.join(assets, "white.glb"), [(1.0, 1.0, 1.0)] * MATERIALS_PER_ROOM, shades(230))
    white_scene = add_scene(dai, project, "white", "white.glb")
    picture = os.path.join(tmp, "white.png")
    dai.ok("render.shot", out=picture, **dict(PICTURE, **white_scene))
    share = coloured(picture, png_samples)
    check(share < 0.02, "the control: a white figure does not count as coloured (%.0f %%)" % (100 * share))
    before = measured(dai)
    flood = add_scene(dai, project, "main", "flood.glb")
    dai.ok("sim.step", ticks=2, **flood)
    after = measured(dai)
    errors = [e["message"] for e in dai.ok("state.errors")["errors"]]
    check(any("material" in e and "512" in e for e in errors), "running out is said: %s" % errors[:3])
    check(after["materials"] < before["materials"],
          "and the model that did not fit leaves nothing behind: %s after %s" % (after, before))


def scene_memory_checks(dai, check, tmp, png_samples):
    os.makedirs(tmp, exist_ok=True)
    walk_checks(dai, check, tmp, png_samples)
    too_many_checks(dai, check, tmp, png_samples)


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    scene_memory_checks(session, test_agent.check, os.path.abspath(sys.argv[1]), test_agent.png_samples)
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

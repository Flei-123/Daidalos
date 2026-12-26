"""The front of the picture tube as a model of its own, taken out of the library's
television, whose single material covers all of it. Its UVs span the picture once."""
import json
import struct

NEAREST, FARTHEST = 0.13, 0.187         # metres in front of the middle: the glass, not the rim
LEFT, RIGHT = -0.27, 0.13               # beside it are the knobs
FACING = 0.8
LIFT = 0.0008                           # metres in front of the glass that stays
FLOAT, UINT = 5126, 5125
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}
CODE = {5126: "f", 5125: "I", 5123: "H"}


def read_glb(path):
    with open(path, "rb") as f:
        data = f.read()
    size = struct.unpack_from("<I", data, 12)[0]
    return json.loads(data[20:20 + size]), data[28 + size:]


def read(gltf, blob, index):
    accessor = gltf["accessors"][index]
    view = gltf["bufferViews"][accessor["bufferView"]]
    layout = "<%d%s" % (WIDTH[accessor["type"]], CODE[accessor["componentType"]])
    stride = view.get("byteStride") or struct.calcsize(layout)
    start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    return [struct.unpack_from(layout, blob, start + i * stride) for i in range(accessor["count"])]


def glass_of(path):
    gltf, blob = read_glb(path)
    part = gltf["meshes"][0]["primitives"][0]
    points, normals = (read(gltf, blob, part["attributes"][name]) for name in ("POSITION", "NORMAL"))
    corners = [i for i, in read(gltf, blob, part["indices"])]
    glass = [NEAREST < p[2] < FARTHEST and LEFT < p[0] < RIGHT and n[2] > FACING for p, n in zip(points, normals)]
    triangles = [corners[i:i + 3] for i in range(0, len(corners), 3)]
    return points, normals, [t for t in triangles if all(glass[i] for i in t)]


def write_glb(path, columns, indices):
    blob, views, accessors = b"", [], []
    for kind, code, rows in [*columns, ("SCALAR", UINT, [(i,) for i in indices])]:
        packed = b"".join(struct.pack("<%d%s" % (WIDTH[kind], CODE[code]), *row) for row in rows)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(packed)})
        accessors.append({"bufferView": len(views) - 1, "componentType": code, "count": len(rows), "type": kind,
                          "min": [min(c) for c in zip(*rows)], "max": [max(c) for c in zip(*rows)]})
        blob += packed
    gltf = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "glass"}],
            "materials": [{"name": "screen", "pbrMetallicRoughness": {"baseColorFactor": [0.01, 0.012, 0.012, 1],
                                                                      "metallicFactor": 0, "roughnessFactor": 0.12}}],
            "meshes": [{"name": "glass", "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2},
                                                         "indices": 3, "material": 0}]}],
            "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors}
    text = json.dumps(gltf).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(blob)))
        f.write(struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(blob), 0x004E4942) + blob)


def cut_out(television, out):
    points, normals, triangles = glass_of(television)
    used = sorted({i for t in triangles for i in t})
    place = {old: new for new, old in enumerate(used)}
    xs, ys = ([points[i][axis] for i in used] for axis in (0, 1))
    left, wide, top, tall = min(xs), max(xs) - min(xs), max(ys), max(ys) - min(ys)
    write_glb(out, [("VEC3", FLOAT, [(points[i][0], points[i][1], points[i][2] + LIFT) for i in used]),
                    ("VEC3", FLOAT, [normals[i] for i in used]),
                    ("VEC2", FLOAT, [((points[i][0] - left) / wide, (top - points[i][1]) / tall) for i in used])],
              [place[i] for t in triangles for i in t])
    return wide / tall

"""Takes skeleton and clips out of a .glb, leaving the surface as it stands at rest."""
import json
import struct

import numpy as np

from glb_skinning import Glb, positions, primitives

FLOAT, VEC3 = 5126, "VEC3"


def add_points(glb, points):
    points = points.astype(np.float32)
    glb.doc["bufferViews"].append({"buffer": 0, "byteOffset": len(glb.bin), "byteLength": points.nbytes})
    glb.bin += points.tobytes()
    glb.doc["accessors"].append({"bufferView": len(glb.doc["bufferViews"]) - 1, "componentType": FLOAT,
                                 "count": len(points), "type": VEC3,
                                 "min": points.min(0).tolist(), "max": points.max(0).tolist()})
    return len(glb.doc["accessors"]) - 1


def normals_of(points, index):
    out = np.zeros_like(points)
    face = np.cross(points[index[:, 1]] - points[index[:, 0]], points[index[:, 2]] - points[index[:, 0]])
    for corner in range(3):
        np.add.at(out, index[:, corner], face)
    return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)


def baked(glb):
    """One node and mesh per placed mesh, vertices already in model space."""
    points, first = positions(glb), 0
    nodes, meshes = [], []
    for _, node, primitive in list(primitives(glb)):
        attributes = {k: v for k, v in primitive["attributes"].items()
                      if not k.startswith(("JOINTS_", "WEIGHTS_", "TANGENT"))}
        count = glb.doc["accessors"][attributes["POSITION"]]["count"]
        part = points[first:first + count]
        first += count
        index = glb.read(primitive["indices"])[:, 0] if "indices" in primitive else np.arange(count)
        attributes["POSITION"] = add_points(glb, part)
        attributes["NORMAL"] = add_points(glb, normals_of(part, index.astype(int).reshape(-1, 3)))
        meshes.append({"primitives": [dict(primitive, attributes=attributes)]})
        nodes.append({"mesh": len(meshes) - 1, "name": node.get("name", "mesh")})
    return nodes, meshes


def strip(source, out, **placed):
    """`placed` (rotation, scale) stands the result the way another author would have."""
    glb = Glb(source)
    nodes, meshes = baked(glb)
    top = list(range(len(nodes)))
    if placed:
        nodes.append(dict(placed, name="placed", children=top))
        top = [len(nodes) - 1]
    doc = {k: v for k, v in glb.doc.items() if k not in ("skins", "animations")}
    doc.update(nodes=nodes, meshes=meshes, scenes=[{"nodes": top}], scene=0,
               buffers=[{"byteLength": len(glb.bin)}])
    text = json.dumps(doc).encode()
    text += b" " * (-len(text) % 4)
    body = bytes(glb.bin) + b"\0" * (-len(glb.bin) % 4)
    with open(out, "wb") as handle:
        handle.write(struct.pack("<4sIIII", b"glTF", 2, 28 + len(text) + len(body), len(text), 0x4E4F534A) + text)
        handle.write(struct.pack("<II", len(body), 0x004E4942) + body)

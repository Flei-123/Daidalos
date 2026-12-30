"""Poses a skinned .glb and measures what a bad rig does to its surface: a crack is a number."""
import json
import struct

import numpy as np

COMPONENTS = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
WIDTHS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
WELD_M = 1e-4
# An edge counts as torn when it grows by half AND by this share of the body height:
# low poly joints stretch short edges a lot without any visible damage.
TORN_RATIO, TORN_SHARE = 1.5, 0.04


class Glb:
    def __init__(self, path):
        with open(path, "rb") as handle:
            data = handle.read()
        length = struct.unpack("<I", data[12:16])[0]
        self.doc = json.loads(data[20:20 + length])
        self.bin = bytearray(data[28 + length:])

    def read(self, index):
        accessor = self.doc["accessors"][index]
        view = self.doc["bufferViews"][accessor["bufferView"]]
        kind, width = COMPONENTS[accessor["componentType"]], WIDTHS[accessor["type"]]
        size = np.dtype(kind).itemsize * width
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        stride = view.get("byteStride", size)
        raw = np.frombuffer(bytes(self.bin), np.uint8)
        rows = start + np.arange(accessor["count"])[:, None] * stride + np.arange(size)
        out = np.frombuffer(raw[rows].tobytes(), kind).reshape(accessor["count"], width)
        if accessor.get("normalized"):
            return out.astype(np.float64) / np.iinfo(kind).max
        return out


def quat_matrix(q):
    x, y, z, w = q / np.linalg.norm(q)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def local_matrix(node, posed):
    if "matrix" in node and not posed:
        return np.array(node["matrix"], np.float64).reshape(4, 4).T
    t = np.array(posed.get("translation", node.get("translation", (0, 0, 0))), np.float64)
    r = np.array(posed.get("rotation", node.get("rotation", (0, 0, 0, 1))), np.float64)
    s = np.array(posed.get("scale", node.get("scale", (1, 1, 1))), np.float64)
    out = np.eye(4)
    out[:3, :3] = quat_matrix(r) * s
    out[:3, 3] = t
    return out


def sample(glb, animation, time):
    """node -> {path: value} of one moment of a clip."""
    posed = {}
    for channel in animation["channels"]:
        curve = animation["samplers"][channel["sampler"]]
        times, values = glb.read(curve["input"])[:, 0], glb.read(curve["output"]).astype(np.float64)
        b = min(int(np.searchsorted(times, time, side="right")), len(times) - 1)
        a = max(b - 1, 0)
        u = 0 if times[b] <= times[a] else np.clip((time - times[a]) / (times[b] - times[a]), 0, 1)
        end = values[b]
        if channel["target"]["path"] == "rotation" and np.dot(values[a], end) < 0:
            end = -end
        posed.setdefault(channel["target"]["node"], {})[channel["target"]["path"]] = values[a] * (1 - u) + end * u
    return posed


def world_matrices(glb, posed):
    nodes = glb.doc["nodes"]
    world = [None] * len(nodes)
    parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}

    def of(i):
        if world[i] is None:
            local = local_matrix(nodes[i], posed.get(i, {}))
            world[i] = of(parent[i]) @ local if i in parent else local
        return world[i]

    return [of(i) for i in range(len(nodes))]


def primitives(glb):
    for index, node in enumerate(glb.doc["nodes"]):
        if "mesh" in node:
            for primitive in glb.doc["meshes"][node["mesh"]]["primitives"]:
                yield index, node, primitive


def positions(glb, posed=None):
    """Every vertex of every mesh in model space, in the order of primitives()."""
    world = world_matrices(glb, posed or {})
    out = []
    for index, node, primitive in primitives(glb):
        attributes = primitive["attributes"]
        points = glb.read(attributes["POSITION"]).astype(np.float64)
        points = np.c_[points, np.ones(len(points))]
        if "skin" not in node:
            out.append((points @ world[index].T)[:, :3])
            continue
        skin = glb.doc["skins"][node["skin"]]
        inverse = glb.read(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
        palette = np.array([world[j] @ inverse[k] for k, j in enumerate(skin["joints"])])
        joints = glb.read(attributes["JOINTS_0"]).astype(int)
        weights = glb.read(attributes["WEIGHTS_0"]).astype(np.float64)
        weights = weights / weights.sum(1, keepdims=True)
        blend = np.einsum("vk,vkij->vij", weights, palette[joints])
        out.append(np.einsum("vij,vj->vi", blend, points)[:, :3])
    return np.vstack(out)


def triangles(glb):
    out, first = [], 0
    for _, _, primitive in primitives(glb):
        count = glb.doc["accessors"][primitive["attributes"]["POSITION"]]["count"]
        index = glb.read(primitive["indices"])[:, 0] if "indices" in primitive else np.arange(count)
        out.append(index.astype(int).reshape(-1, 3) + first)
        first += count
    return np.vstack(out)


def edges(rest, tris):
    """Edges of the surface welded at texture and material seams."""
    _, welded = np.unique(np.round(rest / WELD_M).astype(np.int64), axis=0, return_inverse=True)
    one = np.vstack([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]])
    _, keep = np.unique(np.sort(welded.reshape(-1)[one], axis=1), axis=0, return_index=True)
    return one[keep]


def stretch(path, clip, frames=12):
    """Worst edge growth (share of the body height) and torn edges over a clip."""
    glb = Glb(path)
    animation = next(a for a in glb.doc["animations"] if a["name"] == clip)
    duration = max(glb.read(s["input"])[:, 0].max() for s in animation["samplers"])
    rest = positions(glb)
    height = rest[:, 1].max() - rest[:, 1].min()
    pairs = edges(rest, triangles(glb))
    length = np.linalg.norm(rest[pairs[:, 0]] - rest[pairs[:, 1]], axis=1)
    worst, torn = 0.0, 0
    for frame in range(frames):
        now = positions(glb, sample(glb, animation, duration * frame / frames))
        grown = np.linalg.norm(now[pairs[:, 0]] - now[pairs[:, 1]], axis=1)
        worst = max(worst, float((grown - length).max() / height))
        torn = max(torn, int(((grown > length * TORN_RATIO) & (grown - length > height * TORN_SHARE)).sum()))
    return {"worst_stretch": round(worst, 3), "torn_edges": torn, "edges": len(pairs)}

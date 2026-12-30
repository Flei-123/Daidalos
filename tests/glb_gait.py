"""Poses the skeleton of a walking .glb and measures how much the body over its legs moves."""
import numpy as np

from glb_skinning import Glb, sample, world_matrices

SAMPLES = 24


def turn_between(a, b):
    """Degrees between two rotation matrices."""
    return float(np.degrees(np.arccos(np.clip((np.trace(a.T @ b) - 1) / 2, -1, 1))))


def rotation(matrix):
    u, _, v = np.linalg.svd(matrix[:3, :3])
    return u @ v


def widest_turn(matrices):
    return max(turn_between(a, b) for a in matrices for b in matrices)


def body_motion(path, clip):
    """Heights as shares of the hind leg, turns in degrees: `bend` against the parent, `turn` in the world."""
    glb = Glb(path)
    animation = next(a for a in glb.doc["animations"] if a["name"] == clip)
    duration = max(glb.read(s["input"])[:, 0].max() for s in animation["samplers"])
    nodes = glb.doc["nodes"]
    index = {node.get("name"): i for i, node in enumerate(nodes)}
    parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
    rest = world_matrices(glb, {})
    leg = rest[index["thigh_l"]][1, 3] - rest[index["toe_l"]][1, 3]
    frames = [world_matrices(glb, sample(glb, animation, duration * k / SAMPLES)) for k in range(SAMPLES)]

    def world(name):
        return [rotation(f[index[name]]) for f in frames]

    def height(name):
        return np.array([f[index[name]][1, 3] for f in frames])

    bend = {name: widest_turn([rotation(f[parent[index[name]]]).T @ rotation(f[index[name]]) for f in frames])
            for name in ("spine", "neck", "head")}
    hips, chest = height("hips"), height("upper_chest")
    return {"hips_bob": float(np.ptp(hips) / leg), "chest_bob": float(np.ptp(chest) / leg),
            "back_tilt": float(np.ptp(chest - hips) / leg), "bend": bend,
            "turn": {name: widest_turn(world(name)) for name in ("hips", "upper_chest", "head")}}

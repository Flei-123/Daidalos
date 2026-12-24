"""A project and its scenes, written through `dai serve` alone: the commands are
the ones an agent has over the CLI or MCP (docs/AGENT_API.md)."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
# Read when dai_mcp is loaded: baking the light of a street takes longer than its usual five minutes.
os.environ.setdefault("DAI_MCP_TIMEOUT", "1800")
from dai_mcp import Engine  # noqa: E402

PROJECT = os.path.join(HERE, "project")
BOX, CYLINDER = 1, 2
BEVEL, SUBDIVIDE = 1, 2
SUBTRACT = 2
# Lit by the light probes: copies stay one draw call, a light map each would split them.
MANY = {"renderer.bake": 2}


class Failed(Exception):
    pass


def order(engine, command, **args):
    answer = engine.call(command, args)
    if not answer["ok"]:
        raise Failed("%s: %s" % (command, answer["error"]))
    return answer["data"]


class Stage:
    """One scene. Sizes are full sizes in metres, positions are centres."""

    def __init__(self, engine, scene):
        self.engine, self.scene, self.count = engine, scene, 0
        before = os.path.join(PROJECT, scene)
        if os.path.exists(before):
            os.remove(before)
        self.run("scene.create")

    def run(self, command, **args):
        return order(self.engine, command, project=PROJECT, scene=self.scene, **args)

    def add(self, name, props, **args):
        self.count += 1
        return self.run("scene.add", name="%s_%d" % (name, self.count), props=props, **args)["id"]

    def box(self, name, size, at, material, bevel=0.0, soft=False, turn=0, lean=0, **args):
        """`bevel` rounds the edges, `soft` turns the box into a cushion."""
        props = dict(shape_props(BOX, size), material=material)
        if soft:
            props.update(modifiers((BEVEL, dict(width=bevel, segments=2)), (SUBDIVIDE, dict(level=2, smooth=1))))
        elif bevel:
            props.update(modifiers((BEVEL, dict(width=bevel, segments=2))))
        props.update(args.pop("props", {}))
        return self.add(name, props, size=size, position=at, rotation=[lean, turn, 0], motion="static", **args)

    def rod(self, name, diameter, length, at, material, rotation=(0, 0, 0), segments=24, **args):
        size = [diameter, length, diameter]
        props = dict(shape_props(CYLINDER, size), material=material)
        props["blockout.segments"] = segments
        props.update(args.pop("props", {}))
        return self.add(name, props, size=size, position=at, rotation=list(rotation), motion="static", **args)

    def wall_with_openings(self, name, size, at, material, openings, **args):
        """`openings` are (size, offset from the middle of the wall). In one
        piece, so that its baked light has no seams (docs/LIGHTING.md)."""
        wall = self.box(name, size, at, material, props={"csg.op": SUBTRACT}, **args)
        for opening, offset in openings:
            cutter = dict(shape_props(BOX, opening), **{"renderer.enabled": 0, "rigidbody.enabled": 0})
            self.add(name + "Opening", cutter, size=opening, position=offset, parent=wall)

    def model(self, name, asset, at, turn=0, scale=1, props=None):
        """One model of assets.model(). Many of a kind want `props=MANY`."""
        self.add(name, dict({"node.asset": asset}, **(props or {})), size=[scale] * 3, position=at,
                 rotation=[0, turn, 0], motion="static")

    def lamp(self, name, kind, at, color, intensity, reach, props=None, **args):
        wanted = dict({"light.color": color}, **(props or {}))
        return self.add(name, wanted, kind="light", light=kind, position=at, intensity=intensity, range=reach, **args)

    def camera(self, name, eye, target):
        self.add(name, {}, kind="camera", position=eye, look_at=target)

    def reflections(self, name, center, size):
        """What is inside reflects a picture taken at the centre: keep it clear."""
        self.add(name, {}, kind="reflection", position=center, size=size)

    def surroundings(self, text):
        self.add("Surroundings", {"environment": text}, kind="empty")


def shape_props(kind, size):
    return {"blockout.kind": kind, "blockout.size": list(size)}


def modifiers(*stack):
    props = {"modifier.count": len(stack)}
    for slot, (kind, fields) in enumerate(stack):
        props["modifier.%d.type" % slot] = kind
        for field, value in fields.items():
            props["modifier.%d.%s" % (slot, field)] = value
    return props

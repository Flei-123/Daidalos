"""Decals as nodes and from scripts: they colour what they lie on, ride on what moves, fade with
the time of the game, and feet leave prints (docs/DECALS.md)."""
import os
import struct
import zlib

BLOOD = "daidalos-material 1\ncolor 0.9 0.02 0.02\nroughness 0.4\n"

LAY_JS = """var number = 0;
function frame() {
    if (number) return;
    number = kit.decal("blood.daimat", { at: [0, 0.61, 0], on: scene.find("%s"), size: 0.5, life: 1, fade: 1 });
}
"""

WALK_JS = """var steps = 0;
function frame() {
    node.setPos(self, ++steps * 0.05, 0.5, 0);
    kit.trail(self, "blood.daimat", { step: 0.5 });
}
"""

ABOVE = dict(width=64, height=64, effects="quality=low")


# A picture of the game's own: any shape, any size, its alpha says where it covers.
STICKER = "daidalos-material 1\nbase_color_map sticker.png\nroughness 0.4\n"


def write_sticker(path, width=48, height=20):
    """The left half red, the right half clear."""
    row = b"\0" + b"\xe6\x08\x08\xff" * (width // 2) + b"\xe6\x08\x08\0" * (width - width // 2)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(row * height)) + chunk(b"IEND", b""))


def build(dai, project, scene):
    dai.ok("project.create", path=project)
    assets = os.path.join(project, "assets")
    os.makedirs(assets, exist_ok=True)
    with open(os.path.join(assets, "blood.daimat"), "w") as f:
        f.write(BLOOD)
    with open(os.path.join(assets, "sticker.daimat"), "w") as f:
        f.write(STICKER)
    write_sticker(os.path.join(assets, "sticker.png"))
    dai.ok("scene.create", **scene)
    dai.ok("scene.add", name="World", kind="empty", props={"environment": "sky=1,1,1 ground=1,1,1 ambient=1 fog=0"}, **scene)
    dai.ok("scene.add", name="Floor", size=[40, 0.2, 40], position=[0, -0.1, 0], motion="static", color=[0.6, 0.6, 0.6], **scene)
    dai.ok("scene.add", name="Lift", size=[1, 0.6, 1], position=[0, 0.3, 0], motion="kinematic", color=[0.6, 0.6, 0.6], **scene)


def decal_checks(dai, check, tmp, mean_colour):
    project, out = os.path.join(tmp, "Decals"), os.path.join(tmp, "decals-out")
    os.makedirs(out, exist_ok=True)
    scene = dict(project=project, scene="scenes/lab.daidalos")
    build(dai, project, scene)
    shots = []

    def red_over(x, z, ticks=2):
        """How much redder than green a small place is, seen from above."""
        shots.append(os.path.join(out, "%d.png" % len(shots)))
        dai.ok("render.shot", out=shots[-1], ticks=ticks, eye=[x, 1.4, z + 0.01], target=[x, 0, z], fov=20, **ABOVE, **scene)
        colour = mean_colour(shots[-1])
        return colour[0] - colour[1]

    check(abs(red_over(3, 0)) < 10, "a bare floor is grey")
    dai.ok("scene.add", name="Sticker", kind="decal", size=[2, 1, 0.2], position=[-6, 0, 0], rotation=[-90, 0, 0], props={"material": "sticker.daimat"}, **scene)
    check(red_over(-6.5, 0) > 60, "a picture of one's own lies on the floor")
    check(abs(red_over(-5.5, 0)) < 10, "and is clear where its alpha says so")
    dai.ok("scene.add", name="Stain", kind="decal", size=[1, 1, 0.2], position=[3, 0, 0], rotation=[-90, 0, 0],
           props={"material": "blood.daimat"}, **scene)
    stain = dai.ok("scene.inspect", name="Stain", detail=True, **scene)["nodes"][0]
    check(stain["kind"] == "decal" and stain["size"][0] == 1, "inspect names a decal: %s" % stain)
    check(red_over(3, 0) > 60, "a decal node colours the floor")
    dai.ok("scene.set", node="Stain", props={"decal.opacity": 0}, **scene)
    check(abs(red_over(3, 0)) < 10, "opacity 0 hides it")

    # laid on a lift that then moves away: it goes along and leaves nothing on the floor
    dai.ok("script.write", path="lay.js", source=LAY_JS % "Lift", attach="Floor", **scene)
    dai.ok("sim.start", **scene)
    dai.ok("sim.step", ticks=2)
    check(dai.ok("script.eval", code='__game("decal.count")')["value"] in (1, "1"), "one was laid")
    dai.ok("script.eval", code='node.setPos(scene.find("Lift"), 5, 0.3, 0)')
    check(red_over(5, 0) > 60, "it rides on the lift")
    check(abs(red_over(0, 0)) < 10, "nothing stays where the lift was")
    half, gone = red_over(5, 0, 80), red_over(5, 0, 60)
    check(abs(gone) < 10 < half, "it fades: %d, then %d" % (half, gone))
    dai.ok("sim.stop")

    dai.ok("scene.add", name="Walker", size=[0.2, 1, 0.2], position=[0, 0.5, 0], motion="kinematic", props={"renderer.enabled": 0}, **scene)
    dai.ok("script.write", path="walk.js", source=WALK_JS, attach="Walker", **scene)
    dai.ok("script.write", path="lay.js", source="function frame() {}\n", attach="Floor", **scene)
    dai.ok("sim.start", **scene)
    dai.ok("sim.step", ticks=61)
    prints = float(dai.ok("script.eval", code='__game("decal.count")')["value"])
    check(prints in (5, 6), "three metres of steps leave %g prints" % prints)
    dai.ok("sim.stop")

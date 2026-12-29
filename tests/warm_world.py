"""The tower of parts_world with everything that comes on later: steam, rain on
the floors, a decal, and a floor whose part brings materials, glass, smoke and a
reflection box of its own. For the pipeline gate and for timing a first start."""
import os

import parts_world as tower

MAIN = "scenes/main.daidalos"
PAINTED = "daidalos-material 1\nbase_color_map checker.png\nroughness 0.4\n"
MARK = "daidalos-material 1\nbase_color_map checker.png\nroughness 0.8\n"
PANE = "daidalos-material 1\ntransparency 0.8\nroughness 0.1\n"
ARRIVING_FLOOR = 2      # index of the part that only comes with the lift

# (what comes on, script that switches it on, ticks to watch it)
SWITCHES = [
    ("steam", 'node.setNum(scene.find("steam"), "emitter.enabled", 1)', 90),
    ("rain", 'node.setNum(scene.find("World"), "env.wet", 0.8)', 30),
    ("decal", 'kit.decal("mark.daimat", {at: [0, -2.8, 3], size: 2})', 30),
    ("part", 'kit.liftCall(scene.find("Cabin"), %d)' % ARRIVING_FLOOR, 420),
]


def write_checker(path):
    import struct
    import zlib

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    light, dark = b"\xd0\xc8\xb8\xff", b"\x50\x48\x40\xff"
    rows = b"".join(b"\0" + b"".join((light if (x + y) % 2 else dark) * 8 for x in range(8))
                    for y in range(8) for _ in range(8))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 64, 64, 8, 6, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def write_materials(project):
    assets = os.path.join(project, "assets")
    os.makedirs(assets, exist_ok=True)
    for name, text in (("painted.daimat", PAINTED),
                       ("mark.daimat", MARK), ("pane.daimat", PANE)):
        with open(os.path.join(assets, name), "w") as f:
            f.write(text)
    write_checker(os.path.join(assets, "checker.png"))


def build(dai, project, props=40):
    tower.build(dai, project, props=props)
    write_materials(project)

    def add(scene, name, **more):
        dai.ok("scene.add", project=project, scene=scene, name=name, **more)

    add(MAIN, "World", kind="empty", props={"environment": "fog=0"})
    # land builds pipelines of its own, made while the scene is set up
    add(MAIN, "Land", kind="terrain", size=[64, 0, 0], position=[0, -30, 0])
    add(MAIN, "steam", kind="empty", position=[0, 0.5, 3], props={"emitter.enabled": 0})
    arriving = tower.part_scene(ARRIVING_FLOOR)
    tag = tower.part_name(ARRIVING_FLOOR)
    add(arriving, tag + "Painted", size=[1, 1, 1], position=[2, 0.5, -2], motion="static",
        props={"material": "painted.daimat"})
    add(arriving, tag + "Pane", size=[0.05, 2, 2], position=[2, 1, 1], motion="static",
        props={"material": "pane.daimat"})
    add(arriving, "smoke", kind="empty", position=[3, 0.5, -1])
    add(arriving, tag + "Mirror", kind="empty", position=[6, 2.2, 0], props={"reflection.box": [10, 4.4, 14]})

"""Terrain, water, a scattered wood, sky, air and glowing glass built, played and
filmed through build/dai.

Also leaves its pictures when run on its own:

    python3 tests/agent_land.py <output dir>
"""
import filecmp
import json
import os
import struct
import zlib

GLASS = {
    "name": "sign",
    "materials": {"core": {"color": [0, 0, 0]}, "glass": {"gradient": [[0, 0, 0], [0, 0, 0]], "transparency": 0.9, "roughness": 0.05}},
    "parts": [
        {"name": "core", "material": "core", "shape": {"type": "box", "size": [3, 5, 0.2]}},
        {"name": "shell", "material": "glass", "shape": {"type": "box", "size": [3.4, 5.4, 0.6]}},
    ],
}

SAMPLES, SIZE, LOW, HIGH = 65, 128.0, -5.0, 25.0

TREE = {
    "name": "pine",
    "materials": {"needle": {"color": [0.05, 0.2, 0.06]}, "bark": {"color": [0.3, 0.18, 0.1]}},
    "parts": [
        {"name": "trunk", "material": "bark",
         "shape": {"type": "loft", "path": [[0, 0, 0], [0, 2, 0]], "radius": [[0, 0.15], [1, 0.1]]}},
        {"name": "crown", "material": "needle",
         "shape": {"type": "loft", "path": [[0, 1, 0], [0, 6, 0]], "radius": [[0, 1.2], [1, 0.02]]}},
    ],
}

# 24 pictures a second fall between the 60 ticks; the flow turns on the way.
FILM = """
size 192x108
fps 24
scene scenes/main.daidalos
effects quality=medium
shot lake 0 1
  cam.eye 0,3,16
  cam.target 0,0,0
  Lake.water.flow 2,0,0 0,0,3
  Lake.water.waveStrength 0.1 0.5
"""

# Nothing moves but what the tracks and the drift of sky and air move.
DAWN = """
size 128x72
fps 12
scene scenes/main.daidalos
effects quality=medium tone_curve=neutral
shot dawn 0 1
  cam.eye 0,4,24
  cam.target 0,4,0
  cam.shift 0 0.4
  Sign.glow.brightness 0 2
  Air.air.drift 5,0,0 0,0,9
  Heaven.sky.clouds 0.3 1
"""

CHECKED = """
size 192x108
fps 10
scene scenes/main.daidalos
shot above 0 0.5
  cam.eye 0,12,30
  cam.target 0,0,0
shot buried 0.5 1
  cam.eye 50,2,0
  cam.target 0,0,0
shot sunk 1 1.5
  cam.eye 0,-1,0
  cam.target 0,0,-20
"""


def height(x, z):
    """A bowl of 128 m whose middle is 5 m below the water."""
    return min(HIGH, LOW + 0.012 * (x * x + z * z))


def write_heights(path):
    step = SIZE / (SAMPLES - 1)
    rows = b""
    for j in range(SAMPLES):
        rows += b"\0"
        for i in range(SAMPLES):
            y = height(i * step - SIZE / 2, j * step - SIZE / 2)
            rows += struct.pack(">H", round((y - LOW) / (HIGH - LOW) * 65535))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", SAMPLES, SAMPLES, 16, 0, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def build(dai, project):
    dai.ok("project.create", path=project)
    assets = os.path.join(project, "assets")
    os.makedirs(assets, exist_ok=True)
    write_heights(os.path.join(assets, "bowl.png"))
    with open(os.path.join(project, "pine.json"), "w") as f:
        json.dump(TREE, f)
    dai.ok("model.build", recipe=os.path.join(project, "pine.json"), out=os.path.join(assets, "pine.glb"))
    dai.ok("scene.add", project=project, name="Valley", kind="terrain", size=[SIZE, 0, 0],
           props={"terrain.heights": "bowl.png", "terrain.low": LOW, "terrain.high": HIGH})
    dai.ok("scene.add", project=project, name="Lake", kind="water", props={"water.waveSize": 3})
    dai.ok("scene.add", project=project, name="Wood", kind="scatter",
           props={"node.asset": "pine.glb", "scatter.density": 300, "scatter.slope": 45})
    dai.ok("scene.add", project=project, name="Ball", kind="sphere", size=[1, 1, 1], position=[40, 25, 3],
           motion="dynamic", props={"rigidbody.rollingFriction": 1, "rigidbody.friction": 2})
    dai.ok("scene.add", project=project, name="Sky", kind="empty",
           props={"environment": "sky=0.5,0.6,0.8 ground=0.2,0.2,0.2 ambient=0.8 exposure=1"})
    dai.ok("scene.add", project=project, name="Sun", kind="light", light="sun", look_at=[3, 8, 5], intensity=2)
    with open(os.path.join(project, "sign.json"), "w") as f:
        json.dump(GLASS, f)
    dai.ok("model.build", recipe=os.path.join(project, "sign.json"), out=os.path.join(assets, "sign.glb"))
    dai.ok("scene.add", project=project, name="Heaven", kind="sky",
           props={"sky.sunward": "0:1.5,0.6,0.2;0.4:0.1,0.2,0.6", "sky.away": "0:0.2,0.2,0.4;0.5:0,0.05,0.2",
                  "sky.clouds": 0.8, "sky.cloudLow": [2, 1, 0.5], "sky.cloudHigh": [0.5, 0.3, 0.5],
                  "sky.cloudDrift": [0.3, 0, 0.1], "sky.cloudChange": 0.1, "sky.heaps": 0.5})
    dai.ok("scene.add", project=project, name="Air", kind="air", position=[0, 1, 0],
           props={"air.haze": 0.01, "air.hazeColor": [0.1, 0.2, 0.5], "air.banks": 1})
    # Plain colours share one piece under the model's name, glass keeps its own.
    dai.ok("scene.add", project=project, name="Sign", position=[3, 5, 14],
           props={"node.asset": "sign.glb#sign,glass", "glow.enabled": 1, "glow.brightness": 2})
    dai.ok("scene.add", project=project, name="Camera", kind="camera", position=[0, 14, 40], look_at=[0, 0, 0])


# What each says when it is off and as build() leaves it; the second list shows at high quality only.
LOOKS = [("Sign", "glow.enabled", 0, 1), ("Sign", "glow.brightness", 0, 2), ("Heaven", "sky.clouds", 0, 0.8),
         ("Camera", "camera.shift", 0.3, 0)]
HIGH_LOOKS = [("Lake", "water.gusts", 1, 0), ("Valley", "terrain.relief", 1, 0),
              ("Valley", "terrain.stains", 1, 0), ("Valley", "terrain.snow", 1, 0)]


def scene_checks(dai, check, project):
    nodes = {n["name"]: n for n in dai.ok("scene.inspect", project=project, detail=True)["nodes"]}
    kinds = [nodes[n]["kind"] for n in ("Valley", "Lake", "Wood", "Heaven", "Air")]
    check(kinds == ["terrain", "water", "scatter", "sky", "air"], "scene.inspect names the land: %s" % kinds)
    check(nodes["Valley"]["props"]["terrain.heights"] == "bowl.png" and
          nodes["Lake"]["props"]["water.waveSize"] == 3, "and says what it is made of")
    check(nodes["Heaven"]["props"]["sky.clouds"] == 0.8 and nodes["Air"]["props"]["air.haze"] == 0.01 and
          nodes["Sign"]["props"]["glow.brightness"] == 2, "also of sky, air and glow")
    refused = dai.raw("scene.set", project=project, node="Heaven", props={"sky.away": "0.5:1,1,1;0:1,1,1"})
    check("horizon up" in json.dumps(refused), "colours in the wrong order are refused: %s" % refused)


def physics_checks(dai, check, project):
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=240)
    dai.ok("script.eval", code='node.setNum(scene.find("Lake"), "water.waveStrength", 0.25)')
    waves = dai.ok("script.eval", code='node.getNum(scene.find("Lake"), "water.waveStrength")').get("value")
    dai.ok("script.eval", code='node.setNum(scene.find("Sign"), "glow.brightness", 0.5);'
                               'node.setVec(scene.find("Air"), "air.hazeColor", 1, 0, 0);'
                               'node.setStr(scene.find("Heaven"), "sky.away", "0:1,1,1")')
    glow = dai.ok("script.eval", code='node.getNum(scene.find("Sign"), "glow.brightness")').get("value")
    check(glow == 0.5, "and the glow, the air and the sky: %s" % glow)
    check(waves == 0.25, "a behaviour reads and writes the water: %s" % waves)
    x, y, z = dai.ok("state.query", nodes=["Ball"])["nodes"][0]["pos"]
    dai.ok("sim.stop")
    above = y - height(x, z)
    check(0.4 < above < 0.75, "the ball lies on the ground that is drawn: %.2f m above it" % above)


def picture_checks(dai, check, project, out, png_samples):
    def shot(name, effects="quality=medium"):
        path = os.path.join(out, name + ".png")
        dai.ok("render.shot", project=project, out=path, width=192, height=108, effects=effects)
        return path
    whole = shot("land")
    _, _, seen = png_samples(whole)
    check(len(set(seen)) > 300, "the land shows more than a colour: %d" % len(set(seen)))
    for node in ("Wood", "Lake", "Valley", "Heaven", "Air"):
        dai.ok("scene.set", project=project, node=node, props={"renderer.enabled": 0})
        check(not filecmp.cmp(whole, shot("without_" + node), shallow=False), "%s is part of the picture" % node)
        dai.ok("scene.set", project=project, node=node, props={"renderer.enabled": 1})
    for looks, quality in ((LOOKS, "quality=medium"), (HIGH_LOOKS, "quality=high")):
        before = shot("before", quality)
        for node, name, off, on in looks:
            dai.ok("scene.set", project=project, node=node, props={name: off})
            check(not filecmp.cmp(before, shot("no_" + name, quality), shallow=False), "%s is seen" % name)
            dai.ok("scene.set", project=project, node=node, props={name: on})
    check(filecmp.cmp(whole, shot("again"), shallow=False), "switched on again it is the same picture")
    haze_checks(dai, check, project, shot, png_samples)


def haze_checks(dai, check, project, shot, png_samples):
    """Thick haze without a colour of its own: the far land fades into the sky behind it."""
    def steps(name, colour):
        dai.ok("scene.set", project=project, node="Air", props={"air.haze": 5, "air.hazeColor": colour})
        _, height, seen = png_samples(shot(name))
        width = len(seen) // ((height + 3) // 4)
        rows = [seen[at:at + width] for at in range(0, len(seen), width)]
        return max(abs(a - b) for above, below in zip(rows, rows[1:]) for p, q in zip(above, below) for a, b in zip(p[:3], q[:3]))
    before = {"air.haze": 0.01, "air.hazeColor": [0.1, 0.2, 0.5]}
    dai.ok("scene.set", project=project, node="Heaven", props={"sky.clouds": 0, "sky.heaps": 0})
    own, sky = steps("haze_own", [0, 1, 0]), steps("haze_sky", [0, 0, 0])
    check(own > 60 and sky < 20, "haze without a colour is the sky behind it: largest step %d, with a colour %d" % (sky, own))
    dai.ok("scene.set", project=project, node="Heaven", props={"sky.clouds": 0.8, "sky.heaps": 0.5})
    dai.ok("scene.set", project=project, node="Air", props=before)


def film_checks(dai, check, project, out):
    def render(name, film="lake.film", **args):
        folder = os.path.join(out, name)
        dai.ok("film.render", project=project, film=film, out=folder, samples=2, **args)
        return [os.path.join(folder, n) for n in sorted(os.listdir(folder)) if n.endswith(".png")]
    for name, text in (("lake.film", FILM), ("dawn.film", DAWN), ("checked.film", CHECKED)):
        with open(os.path.join(project, name), "w") as f:
            f.write(text)
    whole = render("whole")
    check(len(whole) == 24 and all(not filecmp.cmp(a, b, shallow=False) for a, b in zip(whole, whole[1:])),
          "the waves move in every picture, also between two ticks")
    part = render("part", **{"from": 0.75, "to": 0.8})
    check(len(part) >= 1 and filecmp.cmp(part[0], whole[18], shallow=False), "a jump shows the waves playing shows")
    dawn = render("dawn", "dawn.film")
    check(all(not filecmp.cmp(a, b, shallow=False) for a, b in zip(dawn, dawn[1:])), "tracks move the dawn in every picture")
    part = render("dawn_part", "dawn.film", **{"from": 0.75, "to": 0.8})
    check(len(part) >= 1 and filecmp.cmp(part[0], dawn[9], shallow=False), "and a jump into it shows what playing shows")
    found = dai.ok("film.check", project=project, film="checked.film").get("findings", [])
    kinds = {name: [f["kind"] for f in found if f["shot"] == name and f["kind"] in ("under", "inside")]
             for name in ("above", "buried", "sunk")}
    check(kinds == {"above": [], "buried": ["under"], "sunk": ["under"]},
          "film.check: the land is no obstacle, being under it is: %s" % found)
    texts = " ".join(f["message"] for f in found)
    check("the ground" in texts and "the water" in texts, "and says which one: %s" % texts)


def land_checks(dai, check, tmp, png_samples):
    project, out = os.path.join(tmp, "Land"), os.path.join(tmp, "land-out")
    os.makedirs(out, exist_ok=True)
    build(dai, project)
    scene_checks(dai, check, project)
    physics_checks(dai, check, project)
    picture_checks(dai, check, project, out, png_samples)
    film_checks(dai, check, project, out)


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    land_checks(session, test_agent.check, os.path.abspath(sys.argv[1]), test_agent.png_samples)
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))

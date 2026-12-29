"""The power grid and dimmable baked light (docs/POWER.md), driven through build/dai:
60 lamps go dark floor by floor without a new bake, only the emergency lamps stay,
and a save or a rewind arrive at the same state.

    DAI=$PWD/build/dai python3 tests/agent_power.py <empty folder>
"""
import os
import sys

from example_scene import example_scene

tower = example_scene("power")

SHOT = {"width": 640, "height": 360}
BAKE = {"samples": 48, "bounces": 3, "density": 6}


# The very first picture after a cut: what glows has to know that its feed is off.
FILM = """size 64x64
fps 10
scene scenes/glow.daidalos
effects look=plain quality=low
shot cover 0 0.1 warmup=0.5
  cam.eye 0,0,3
  cam.target 0,0,0
  cam.fov 10
  Mains.power.off %d
"""


def floor_brightness(png_samples, path):
    """Mean brightness of each floor's strip of the picture, top floor last."""
    width, height, pixels = png_samples(path)
    across = len(range(0, width, 4))
    rows = [pixels[i:i + across] for i in range(0, len(pixels), across)]
    # the three rooms fill the picture between these heights
    bands = [(0.62, 0.86), (0.38, 0.62), (0.14, 0.38)]
    means = []
    for low, high in bands:
        part = [sum(p[:3]) / 3 for row in rows[int(low * len(rows)):int(high * len(rows))]
                for p in row[across * 3 // 10:7 * across // 10]]
        means.append(sum(part) / len(part))
    return means


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def powered(dai, name):
    return value(dai, "kit.powered(scene.find('%s'))" % name)


def power_checks(dai, check, out_dir, png_samples):
    project = os.path.join(out_dir, "Power")
    tower.build(dai, project)
    baked = dai.ok("light.bake", project=project, **BAKE)
    check(len(baked["groups"]) == 2 * tower.FLOORS, "a group per floor and one per floor of exit lamps: %s" % baked["groups"])
    print("light: %d bytes on disk, %d bytes of group layers on the GPU, %.1f s"
          % (baked["bytes"], baked["group_bytes"], baked["seconds"]))
    with open(baked["light"], "rb") as f:
        before = f.read()

    def shot(name):
        out = os.path.join(out_dir, name + ".png")
        dai.ok("render.shot", out=out, **SHOT)
        return floor_brightness(png_samples, out)

    def step_to(tick):
        now = dai.ok("sim.step", ticks=0)["tick"]
        return dai.ok("sim.step", ticks=tick - now)

    dai.ok("sim.start", project=project, seed=4)
    step_to(30)
    lit = shot("0_all_on")
    check(all(powered(dai, "Lamp %d 0 0" % f) for f in range(tower.FLOORS)), "all floors have power")
    check(not powered(dai, "Exit 0"), "exit lamps are dark while the mains holds")

    pictures = []
    for floor in reversed(range(tower.FLOORS)):
        step_to(tower.FAILS_AT + int(tower.floor_delay(floor) * 60) + 20)
        pictures.append(shot("%d_floor_%d_dark" % (tower.FLOORS - floor, floor)))
        check(not powered(dai, "Lamp %d 0 0" % floor), "floor %d is dark" % floor)
        check(powered(dai, "Exit %d" % floor), "its exit lamp stays")
        check(all(powered(dai, "Lamp %d 0 0" % f) for f in range(floor)), "the floors below still have power")
    dark = pictures[-1]
    print("brightness per floor, lit %s, dark %s" % (rounded(lit), rounded(dark)))
    for step, floor in enumerate(reversed(range(tower.FLOORS))):
        check(pictures[step][floor] < lit[floor] * 0.5, "floor %d darkens: %s" % (floor, rounded(pictures[step])))
        for below in range(floor):
            check(pictures[step][below] > lit[below] * 0.7, "floor %d stays lit: %s" % (below, rounded(pictures[step])))
    check(all(d > 2 for d in dark), "the exit lamps still show the room: %s" % rounded(dark))

    with open(baked["light"], "rb") as f:
        check(f.read() == before, "nothing was baked again")
    check(dai.ok("light.status", project=project)["state"] == "fresh", "and the light is still fresh")
    history_checks(dai, check, project, out_dir, step_to)
    film_checks(dai, check, project, out_dir, png_samples)


def film_checks(dai, check, project, out_dir, png_samples):
    scene = dict(project=project, scene="scenes/glow.daidalos")
    dai.ok("scene.create", **scene)
    dai.ok("scene.add", name="Black", kind="empty", props={"environment": "sky=0,0,0 ground=0,0,0 ambient=0 fog=0"}, **scene)
    dai.ok("scene.add", name="Mains", kind="empty", props={"power.supply": 100}, **scene)
    dai.ok("scene.add", name="Cover", size=[1, 1, 1], position=[0, 0, 0], motion="static",
           props={"material": "materials/cover.daimat", "power.from": "Mains"}, **scene)
    shown = []
    for off in (0, 1):
        with open(os.path.join(project, "glow.film"), "w") as f:
            f.write(FILM % off)
        out = os.path.join(out_dir, "glow_%d" % off)
        dai.ok("film.render", project=project, film="glow.film", out=out, samples=1)
        pixels = png_samples(os.path.join(out, sorted(os.listdir(out))[0]))[2]
        shown.append(sum(sum(p[:3]) for p in pixels) / 3 / len(pixels))
    check(shown[0] > 100 and shown[1] < 10, "a film cuts to a dark cover: %s" % rounded(shown))


def rounded(values):
    return [round(v, 1) for v in values]


def history_checks(dai, check, project, out_dir, step_to):
    dai.ok("sim.start", project=project, seed=4)
    step_to(100)
    path = os.path.join(out_dir, "power.state.json")
    saved = dai.ok("state.save", out=path)
    late = dai.ok("sim.step", ticks=200)
    again = dai.ok("sim.seek", tick=late["tick"])
    dai.ok("sim.seek", tick=50)
    replayed = dai.ok("sim.seek", tick=late["tick"])
    check(again["checksum"] == replayed["checksum"], "a rewind arrives at the same state")
    dai.ok("sim.stop")
    loaded = dai.ok("state.load", file=path, project=project, verify=True)
    check(loaded["match"] and loaded["checksum"] == saved["checksum"], "state.load: %s" % loaded)


if __name__ == "__main__":
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    power_checks(session, test_agent.check, os.path.abspath(sys.argv[1]), test_agent.png_samples)
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

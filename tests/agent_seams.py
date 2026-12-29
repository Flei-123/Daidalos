"""Where the parts meet, through build/dai: a lift on the power grid (MOVING.md,
POWER.md), a boat on the storm's waves with a sequence riding it and its captions
(SEA.md, FILM.md, UI.md), and glass, dry and wet, in front of the sea (GLASS.md).
The seams of background parts are in seams_parts.py.

    DAI=$PWD/build/dai python3 tests/agent_seams.py <empty folder>
"""
import json
import math
import os

import seams_parts
from agent_rays import value

HZ = 60
SHOT = {"width": 480, "height": 270}
DROPS_SHOT = {"width": 960, "height": 540}      # in SHOT a drop is smaller than two pixels
MIDDLE = (0.4, 0.6, 0.4, 0.6)       # left, right, top, bottom, as shares of the picture
HORIZON = (0.35, 0.65, 0.02, 0.3)   # sky meets sea there: a drop over even water bends dark into dark
PANE = "daidalos-material 1\ncolor 0.95 0.98 0.97\nroughness 0.05\ntransparency 0.97\nthickness 0.012\nrefraction 1.5\n"
HULL_TOP, HALF = 0.5, 1.2       # above the boat's middle; the middle of the hero capsule above its feet
FOOT_RADIUS = 0.3

LIFT_JS = """function moveFloors() {
    var at = kit.lift(self, { floors: [{ name: "Top", y: 0 }, { name: "Deep", y: -20 }], speed: 6, accel: 3 });
    store.set("run-lift", JSON.stringify(at));
    if (game.tick() === 30) kit.liftCall(self, 1);
}"""

BOAT_JS = """function init() { kit.cutscene.play("film/ride.film", { skip: "", hold: 1 }); }
function frame() {
    kit.cutscene.update({ player: self });
    kit.walk(self, { speed: 4 });
    kit.captions(scene.find("Eyes"));
}"""

# eye and target in the boat's own frame
EYE, TARGET = (0.0, 3.0, 6.0), (0.0, 1.0, 0.0)
FILM = """size 480x270
fps 30
scene scenes/main.daidalos

shot deck 0 30
  cam.space Boat
  cam.eye %s
  cam.target %s
  cam.lens 28
  say 1 8 Hold on to the rail.
""" % (",".join(map(str, EYE)), ",".join(map(str, TARGET)))


def add(dai, project, name, **more):
    dai.ok("scene.add", project=project, name=name, **more)


def node(dai, name):
    pos, rot = value(dai, 'var n = scene.find("%s"); [node.getPos(n), node.getRot(n)]' % name)
    return {"pos": pos, "rot": rot}


def lift_on_the_grid(dai, check, out_dir):
    project = os.path.join(out_dir, "GridLift")
    dai.ok("project.create", path=project)
    add(dai, project, "Generator", position=[9, 0, 0], size=[1, 1, 1], motion="static",
        props={"power.supply": 1000})
    add(dai, project, "Deck", position=[0, 0, 0], size=[4, 0.4, 4], motion="static",
        props={"power.from": "Generator", "power.load": 100})
    dai.ok("script.write", project=project, path="lift.js", source=LIFT_JS, attach="Deck")
    dai.ok("sim.start", project=project)
    state = lambda: json.loads(value(dai, 'store.get("run-lift")'))
    dai.ok("sim.step", ticks=180)
    moving = state()
    check(moving["y"] < -1 and moving["speed"] < 0, "a fed lift travels: %s" % moving)
    value(dai, 'kit.power.set(scene.find("Generator"), false)')
    dai.ok("sim.step", ticks=60)
    halted = state()
    dai.ok("sim.step", ticks=60)
    check(halted["speed"] == 0 and state()["y"] == halted["y"] and halted["y"] > -20,
          "the grid stops it: %s then %s" % (halted, state()))
    value(dai, 'kit.power.set(scene.find("Generator"), true)')
    dai.ok("sim.step", ticks=600)
    check(state()["y"] == -20, "and lets it go on: %s" % state())
    dai.ok("sim.stop")


def in_frame_of(boat, point):
    """A world point in the frame of a node (rot is a quaternion x, y, z, w)."""
    x, y, z = (point[i] - boat["pos"][i] for i in range(3))
    ux, uy, uz, w = -boat["rot"][0], -boat["rot"][1], -boat["rot"][2], boat["rot"][3]
    cx, cy, cz = uy * z - uz * y, uz * x - ux * z, ux * y - uy * x
    return [x + 2 * (w * cx + uy * cz - uz * cy), y + 2 * (w * cy + uz * cx - ux * cz),
            z + 2 * (w * cz + ux * cy - uy * cx)]


def touching(boat, hero):
    """Where the upright capsule's round underside rests on the tilted deck, in the boat's
    frame: its middle alone wanders as the deck tilts under it."""
    x, y, z, w = boat["rot"]
    up = [2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x)]
    drop = [FOOT_RADIUS * up[i] + (HALF - FOOT_RADIUS if i == 1 else 0) for i in range(3)]
    return in_frame_of(boat, [hero["pos"][i] - drop[i] for i in range(3)])


def build_boat(dai, project):
    dai.ok("project.create", path=project)
    add(dai, project, "Sea", kind="water", position=[0, 0, 0], size=[2000, 0, 2000],
        props={"water.seaHeight": 5, "water.seaLength": 120})
    add(dai, project, "Weather", kind="storm", props={"storm.strength": 1})
    add(dai, project, "Boat", position=[0, 0, 0], size=[6, 1, 9], motion="static",
        props={"float.enabled": 1, "float.buoyancy": 8, "float.damping": 4})
    add(dai, project, "Barrel", position=[25, 6, 0], size=[1, 1, 1], motion="dynamic",
        props={"float.enabled": 1})
    add(dai, project, "Hero", kind="capsule", position=[0, HULL_TOP + HALF, 0], size=[0.6, 1.8, 0.6],
        motion="dynamic")
    add(dai, project, "Eyes", kind="camera", position=[0, 3, 6], tag="MainCamera")
    os.makedirs(os.path.join(project, "film"), exist_ok=True)
    with open(os.path.join(project, "film", "ride.film"), "w") as out:
        out.write(FILM)
    dai.ok("script.write", project=project, path="hero.js", source=BOAT_JS, attach="Hero")


def boat_in_a_storm(dai, check, out_dir):
    project = os.path.join(out_dir, "Boat")
    build_boat(dai, project)
    dai.ok("sim.start", project=project, seed=5)
    dai.ok("sim.step", ticks=2 * HZ)
    heights, hull, barrel, deck, camera = [], [], [], [], []
    for _ in range(20):
        dai.ok("sim.step", ticks=HZ)
        boat, loose, hero = node(dai, "Boat"), node(dai, "Barrel"), node(dai, "Hero")
        surface = value(dai, "[water.height(%f, %f), water.height(%f, %f)]"
                        % (boat["pos"][0], boat["pos"][2], loose["pos"][0], loose["pos"][2]))
        heights.append(boat["pos"][1])
        hull.append(abs(boat["pos"][1] - surface[0]))
        barrel.append(abs(loose["pos"][1] - surface[1]))
        deck.append(touching(boat, hero))
        view = value(dai, "kit.cutscene.view()")
        camera.append(math.dist(in_frame_of(boat, view["eye"]), EYE))
    check(max(heights) - min(heights) > 1, "the boat rides the waves: %.2f m" % (max(heights) - min(heights)))
    check(sum(hull) / len(hull) < 0.8, "and stays at the surface: %.2f m off on average" % (sum(hull) / len(hull)))
    check(sum(barrel) / len(barrel) < 0.8, "so does a loose barrel: %.2f m" % (sum(barrel) / len(barrel)))
    off = max(math.dist(p, deck[0]) for p in deck)
    check(off < 0.05 and abs(deck[0][1] - HULL_TOP) < 0.05, "the player stands firm on the deck: %.3f m, %s" % (off, deck[0]))
    check(max(camera) < 0.05, "the sequence's camera rides the boat: %.3f m off" % max(camera))
    dai.ok("sim.stop")


def captions_of_the_sequence(dai, check, out_dir):
    dai.ok("sim.start", project=os.path.join(out_dir, "Boat"), seed=5)
    dai.ok("sim.step", ticks=3 * HZ)
    words = [e.get("text", "") for e in dai.ok("ui.dump", width=1280, height=720)["elements"]]
    check("Hold on to the rail." in words, "the sequence's line is a caption of the one UI: %s" % words)
    dai.ok("sim.stop")


def pixels_in(png_samples, path, part):
    """The pixels in a part of the picture that the pane covers."""
    width, height, pixels = png_samples(path)
    across, down = width // 4, height // 4
    left, right, top, bottom = part
    return [pixels[y * across + x][:3] for y in range(int(down * top), int(down * bottom))
            for x in range(int(across * left), int(across * right))]


def mean(pixels):
    return [sum(p[i] for p in pixels) / len(pixels) for i in range(3)]


# The pane is authored where it is seen: a change of a node's values puts it back there.
def build_window(dai, project, strength, drops):
    dai.ok("project.create", path=project)
    add(dai, project, "Sea", kind="water", position=[0, 0, 0], size=[400, 0, 400], props={"water.seaHeight": 0.5})
    add(dai, project, "Weather", kind="storm", props={"storm.strength": strength})
    os.makedirs(os.path.join(project, "assets"), exist_ok=True)
    with open(os.path.join(project, "assets", "pane.daimat"), "w") as out:
        out.write(PANE)
    add(dai, project, "Pane", position=[0, 3.5, 7], size=[1.2, 1.2, 0.012], motion="static",
        props={"material": "pane.daimat", "glass.drops": drops})
    add(dai, project, "Eyes", kind="camera", position=[0, 4, 8], look_at=[0, 0, 0], tag="MainCamera")


def glass_before_the_sea(dai, check, out_dir, png_samples):
    seen = {}
    for name, strength, drops in (("dry", 0, 0), ("rain", 0.45, 0), ("wet", 0.45, 0.8)):
        project = os.path.join(out_dir, "Window_" + name)
        build_window(dai, project, strength, drops)
        dai.ok("sim.start", project=project, seed=5)
        dai.ok("sim.step", ticks=5 * HZ)

        def picture(kind, part=MIDDLE, size=SHOT):
            path = os.path.join(out_dir, "%s_%s.png" % (kind, name))
            dai.ok("render.shot", out=path, **size)
            return pixels_in(png_samples, path, part)

        behind = picture("glass")
        seen[name] = picture("drops", HORIZON, DROPS_SHOT)
        value(dai, 'node.setPos(scene.find("Pane"), 0, -50, 0)')
        dai.ok("sim.step", ticks=1)
        bare = picture("sea")
        apart = max(abs(a - b) for a, b in zip(mean(bare), mean(behind)))
        check(apart < 30, "%s: the sea is seen through the pane: %s without, %s with" % (name, mean(bare), mean(behind)))
        dai.ok("sim.stop")
    changed = sum(1 for a, b in zip(seen["rain"], seen["wet"]) if sum(abs(i - j) for i, j in zip(a, b)) > 12)
    check(changed > len(seen["rain"]) / 100, "drops show on the wet pane: %d of %d pixels" % (changed, len(seen["rain"])))


def seam_checks(dai, check, out_dir, png_samples):
    glass_before_the_sea(dai, check, out_dir, png_samples)
    for part in (lift_on_the_grid, boat_in_a_storm, captions_of_the_sequence) + seams_parts.PARTS:
        part(dai, check, out_dir)


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    seam_checks(session, test_agent.check, os.path.abspath(sys.argv[1]), test_agent.png_samples)
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

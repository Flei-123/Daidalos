"""Where background parts meet the rest (STREAMING.md): water and openings of rooms
that come and go (DIVING.md), ladders and vents of walkers in them, a lift on the
grid whose floor and door are a part (FIGURES.md, POWER.md), and occlusion
culling with the camera under water (OCCLUSION.md). Run by agent_seams.py."""
import math
import os

from agent_rays import value

HZ = 60
PART = "scenes/upper.daidalos"
DOOR_X, DOOR_SHUT_Y, LANDING = 12.1, 4.0, 3.0

CAR_JS = """function moveFloors() {
    kit.lift(self, { floors: [{ name: "0", y: -0.1 },
                              { name: "1", y: 2.9, part: "Upper", doors: [{ node: "Door", slide: [0, 2.5, 0] }] }],
                     doorSeconds: 4 });
}"""

# goals in turn, so one walker proves the lift way and, on the ground, the ladder
WALKER_JS = """var GOALS = %s, at = 0;
function frame() {
    if (kit.goTo(self, GOALS[at], { speed: 2.2, can: ["ladder", "vent", "lift"], height: 1.8, reach: 0.5 }) === "there"
            && at < GOALS.length - 1) at++;
    kit.share("scene-goal", at);
}"""


CRAWLER_JS = """function frame() {
    if (kit.parts.ready("Upper")) kit.goTo(self, [1.5, 0, -8.8], { speed: 1.6, can: ["vent"], height: 0.6, reach: 0.5 });
}"""


def add(dai, project, name, size, position, motion="static", **more):
    if size is not None:
        more["size"] = size
    dai.ok("scene.add", project=project, name=name, position=position, motion=motion, **more)


def way(dai, project, name, kind, points, scene="scenes/main.daidalos", **more):
    props = {"way.kind": kind, "way.points": points}
    props.update(more)
    add(dai, project, name, None, [0, 0, 0], kind="empty", scene=scene, props=props)


def where(dai, name):
    return value(dai, 'node.getPos(scene.find("%s"))' % name)


def water_of(dai, room):
    return value(dai, 'water.room(scene.find("%s"))' % room)


def build_flooded_part(dai, project):
    """A part with a room, a hatch to a room of the main scene and a ladder, and a
    hatch of the main scene that leads into the part's room."""
    dai.ok("project.create", path=project)
    dai.ok("scene.create", project=project, scene=PART)
    add(dai, project, "Tank", None, [0, 2, 0], kind="empty", scene=PART,
        props={"room.size": [8, 4, 18], "room.water": 3})
    add(dai, project, "Tower", [3, 3, 3], [-2.5, 1.5, 0], scene=PART)
    way(dai, project, "Ladder", "ladder", "-0.6 0 0, -0.6 3 0, -1.6 3 0", scene=PART)
    add(dai, project, "VentRoom", [3, 1, 3], [1.5, -0.5, -8.5], scene=PART)
    way(dai, project, "Vent", "vent", "1.5 0 -4.6, 1.5 0 -7.6", scene=PART, **{"way.height": 0.9})
    add(dai, project, "Ground", [20, 1, 10], [0, -0.5, 0])
    add(dai, project, "Upper", None, [0, 0, 0], kind="empty", props={"part.file": PART})
    add(dai, project, "Store", None, [12, 2, 0], kind="empty", props={"room.size": [4, 4, 4], "room.water": 1})
    add(dai, project, "Hatch", None, [8, 0.5, 0], kind="empty",
        props={"opening.a": "Store", "opening.b": "Tank", "opening.size": [1, 1, 0], "opening.open": 1})
    add(dai, project, "Walker", [0.5, 1.8, 0.5], [3, 1.15, 0], "dynamic", kind="capsule")
    dai.ok("script.write", project=project, path="walker.js", source=WALKER_JS % "[[-2.5, 3, 0]]",
           attach="Walker")
    add(dai, project, "Crawler", [0.5, 0.5, 0.5], [2, 0.5, -3], "dynamic", kind="capsule")
    dai.ok("script.write", project=project, path="crawler.js", source=CRAWLER_JS, attach="Crawler")


def flooded_part(dai, project):
    """Loads, unloads and loads again; answers what was seen on the way."""
    seen = {}
    dai.ok("sim.start", project=project, seed=5)
    dai.ok("sim.step", ticks=2 * HZ)
    seen["alone"] = water_of(dai, "Store")
    value(dai, "kit.parts.load('Upper')")
    dai.ok("sim.step", ticks=15 * HZ)
    seen["joined"] = [water_of(dai, "Store"), water_of(dai, "Tank")]
    seen["climbed"] = where(dai, "Walker")
    seen["crawled"] = where(dai, "Crawler")
    value(dai, "kit.parts.unload('Upper')")
    dai.ok("sim.step", ticks=5 * HZ)
    seen["apart"] = water_of(dai, "Store")
    value(dai, "kit.parts.load('Upper')")
    dai.ok("sim.step", ticks=2 * HZ)
    seen["again"] = [water_of(dai, "Store"), water_of(dai, "Tank")]
    return seen


def water_and_ways_of_a_part(dai, check, out_dir):
    project = os.path.join(out_dir, "FloodedPart")
    build_flooded_part(dai, project)
    seen = flooded_part(dai, project)
    store, tank = seen["joined"]
    check(abs(seen["alone"] - 1) < 1e-3, "a hatch to a room that is not loaded stays dry: %s" % seen["alone"])
    check(store > 2 and abs(store - tank) < 0.1, "the loaded room levels with it: %s" % seen["joined"])
    check(seen["climbed"][1] > 3, "a walker climbs the part's ladder through the water: %s" % seen["climbed"])
    check(seen["crawled"][2] < -7.5, "a crawler takes the part's vent through the water: %s" % seen["crawled"])
    check(abs(seen["apart"] - store) < 1e-3, "unloading keeps the water where it is: %s" % seen["apart"])
    check(math.dist(seen["again"], seen["joined"]) < 0.05, "and it is there again: %s" % seen["again"])
    dai.ok("sim.stop")
    again = flooded_part(dai, project)
    check(again == seen, "the same run again: %s / %s" % (again, seen))
    dai.ok("sim.stop")


def build_grid_lift(dai, project):
    dai.ok("project.create", path=project)
    dai.ok("scene.create", project=project, scene=PART)
    add(dai, project, "Door", [0.2, 2, 2], [DOOR_X, DOOR_SHUT_Y, -4], "kinematic", scene=PART)
    add(dai, project, "Ground", [15, 1, 10], [2.5, -0.5, 0])
    add(dai, project, "Landing", [4, 0.4, 3], [14, 2.8, -4])
    add(dai, project, "Upper", None, [0, 0, 0], kind="empty", props={"part.file": PART})
    add(dai, project, "Generator", [1, 1, 1], [-4, 0.5, 4], props={"power.supply": 100})
    add(dai, project, "Car", [2, 0.2, 2], [11, -0.1, -4], "kinematic",
        props={"power.from": "Generator", "power.load": 1})
    way(dai, project, "LiftWay", "lift", "9.3 0 -4, 11 0 -4, 11 3 -4, 12.8 3 -4", **{"way.lift": "Car"})
    add(dai, project, "Walker", [0.5, 1.8, 0.5], [6, 1.15, -4], "dynamic", kind="capsule")
    dai.ok("script.write", project=project, path="car.js", source=CAR_JS, attach="Car")
    dai.ok("script.write", project=project, path="walker.js", source=WALKER_JS % "[[14, 3, -4]]",
           attach="Walker")


def lift_of_a_part_on_the_grid(dai, check, out_dir):
    project = os.path.join(out_dir, "PartLift")
    build_grid_lift(dai, project)
    dai.ok("sim.start", project=project, seed=5)
    value(dai, 'kit.power.set(scene.find("Generator"), false)')
    dai.ok("sim.step", ticks=8 * HZ)
    waiting = where(dai, "Walker")
    check(waiting[1] < 1.5 and waiting[0] < 10, "without power the walker stays down: %s" % waiting)
    value(dai, 'kit.power.set(scene.find("Generator"), true)')
    through = []            # door heights at the ticks the walker is in the doorway
    for _ in range(25 * HZ // 6):
        dai.ok("sim.step", ticks=6)
        x, y, _ = where(dai, "Walker")
        if y > LANDING and abs(x - DOOR_X) < 0.3:
            through.append(where(dai, "Door")[1])
    there = where(dai, "Walker")
    check(there[0] > 13 and there[1] > LANDING, "it waits, rides and walks out: %s" % there)
    check(through and min(through) > DOOR_SHUT_Y + 2.4, "only through the open door: %s" % through)
    dai.ok("sim.stop")


def build_underwater_wall(dai, project):
    dai.ok("project.create", path=project)
    add(dai, project, "Sea", None, [0, 0, 0], kind="water", props={"water.seaHeight": 5})
    add(dai, project, "Floor", [30, 1, 30], [0, -0.5, 0], color=[0.5, 0.45, 0.35])
    add(dai, project, "Wall", [6, 8, 0.4], [0, 4, 0], color=[0.6, 0.6, 0.6])
    for i in range(30):
        add(dai, project, "Crate%d" % i, [0.8, 0.8, 0.8], [-2.5 + i % 6, 0.5 + i // 6 * 1.5, -3],
            color=[0.8, 0.3, 0.1])
    add(dai, project, "Buoy", [1, 1, 1], [5, 5, -2], color=[0.9, 0.8, 0.1])


def occlusion_under_water(dai, check, out_dir):
    project = os.path.join(out_dir, "DeepWall")
    build_underwater_wall(dai, project)
    dai.ok("sim.start", project=project, seed=5)
    dai.ok("sim.step", ticks=HZ)
    for name, height in (("under", 2.5), ("waterline", 5.0)):
        pictures = []
        for culling in (False, True):
            path = os.path.join(out_dir, "%s_%s.png" % (name, culling))
            view = {"eye": [1, height, 8], "target": [0, height, 0], "width": 480, "height": 270}
            dai.ok("render.shot", out=path, occlusion=culling, **view)
            with open(path, "rb") as picture:
                pictures.append(picture.read())
        seen = dai.ok("perf", ticks=1, **view)
        check(pictures[0] == pictures[1], "%s looks the same with occlusion culling" % name)
        check(seen["hidden"] >= 10, "%s: the wall hides the crates: %s" % (name, seen["hidden"]))
    dai.ok("sim.stop")


PARTS = (water_and_ways_of_a_part, lift_of_a_part_on_the_grid, occlusion_under_water)

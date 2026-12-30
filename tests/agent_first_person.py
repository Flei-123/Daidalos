"""kit.firstPerson, kit.use through its camera, ducking and hiding, driven through build/dai."""
import math
import os

PIXELS_PER_RADIAN = 1 / 0.0025          # kit.firstPerson's default sensitivity

PLAYER = """
function frame() {
    var me = kit.firstPerson(self, { camera: scene.find("Eyes"), steps: "step" });
    store.set("run-me", JSON.stringify(me));
    store.set("run-look", JSON.stringify(kit.use(self, { from: scene.find("Eyes") })));
}
"""
WATCHER = """
function frame() {
    var e = kit.enemy(self, { target: scene.find("Player"), sight: 12, fov: 120, speed: 0.01, chaseSpeed: 0.01 });
    store.set("run-watcher", JSON.stringify({ state: e.state, sees: e.sees }));
}
"""
SCRIPTS = {
    "player.js": ("Player", PLAYER),
    "watcher.js": ("Watcher", WATCHER),
    "low_key.js": ("LowKey", 'function frame() { kit.pickup(self, { item: "low" }); }'),
    "high_key.js": ("HighKey", 'function frame() { kit.pickup(self, { item: "high" }); }'),
    "cupboard.js": ("Cupboard", 'function frame() { store.set("run-inside", "" + kit.hideout(self)); }'),
}


def build_room(dai, project):
    dai.ok("project.create", path=project)

    def add(name, size, position, motion="static", **more):
        dai.ok("scene.add", project=project, name=name, size=size, position=position, motion=motion, **more)

    add("Floor", [20, 1, 20], [0, -0.5, 0])
    add("Player", [0.5, 0.9, 0.5], [0, 0.45, 6], "dynamic")
    add("Beam", [4, 1, 1], [0, 1.7, 3])                 # 1.2 m of air under it
    add("LowKey", [0.2, 0.1, 0.2], [5, 0.05, 6])
    add("HighKey", [0.2, 0.1, 0.2], [5, 1.9, 6])        # straight above the other
    add("Shelf", [0.4, 0.05, 0.6], [5.1, 1.8, 6])
    add("Watcher", [0.6, 1.2, 0.6], [-6, 0.6, 0], "dynamic", rotation=[0, 180, 0])
    add("Back", [2, 2, 0.1], [-6, 1, 7.4])
    dai.ok("scene.add", project=project, name="Cupboard", kind="empty", position=[-6, 0.45, 7])
    dai.ok("scene.add", project=project, name="Eyes", kind="camera", position=[0, 1.6, 6], tag="MainCamera")
    for path, (node, source) in SCRIPTS.items():
        dai.ok("script.write", project=project, path=path, source=source, attach=node)


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def shared(dai, name):
    return value(dai, "kit.shared('run-%s', null)" % name)


def where(dai, name):
    return dai.ok("state.query", nodes=[name])["nodes"][0]["pos"]


def stand(dai, x, z):
    value(dai, "node.setPos(scene.find('Player'), %f, 0.45, %f)" % (x, z))
    dai.ok("sim.step", ticks=3)


def look(dai, yaw, pitch):
    """Moves the mouse until the view points there."""
    me = shared(dai, "me")
    dai.ok("sim.step", ticks=1, mouse=[(me["yaw"] - yaw) * PIXELS_PER_RADIAN, (me["pitch"] - pitch) * PIXELS_PER_RADIAN, 0])
    dai.ok("sim.step", ticks=2, mouse=[0, 0, 0])


def press(dai, key="e"):
    dai.ok("sim.step", ticks=3, hold=[key])
    dai.ok("sim.step", ticks=3)


def looks_and_walks(dai, check):
    me = shared(dai, "me")
    check(abs(where(dai, "Eyes")[1] - 1.55) < 0.05, "the camera is at the eyes: %s" % where(dai, "Eyes"))
    look(dai, -math.pi / 2, 0.3)
    me = shared(dai, "me")
    check(abs(me["yaw"] + math.pi / 2) < 0.01 and abs(me["pitch"] - 0.3) < 0.01, "the mouse turns it: %s" % me)
    dai.ok("sim.step", ticks=30, hold=["w"])
    at = where(dai, "Player")
    check(at[0] > 0.8 and abs(at[2] - 6) < 0.1, "W goes where it looks: %s" % at)
    look(dai, -math.pi / 2, 9)
    check(shared(dai, "me")["pitch"] <= 1.41, "it does not look over its own back")


def ducks(dai, check):
    stand(dai, 0, 6)
    look(dai, 0, 0)
    dai.ok("sim.step", ticks=20, hold=["c"])
    check(abs(where(dai, "Eyes")[1] - 0.85) < 0.05, "C ducks: %s" % where(dai, "Eyes"))
    dai.ok("sim.step", ticks=20)
    check(where(dai, "Eyes")[1] > 1.5, "and up again")
    stand(dai, 0, 3)
    dai.ok("sim.step", ticks=20)
    check(where(dai, "Eyes")[1] < 1.0, "under a beam the head stays down: %s" % where(dai, "Eyes"))


def uses_what_it_looks_at(dai, check):
    """Two keys, one above the other: only the pitch tells them apart."""
    stand(dai, 3.6, 6)
    look(dai, -math.pi / 2, -0.8)
    check(shared(dai, "look")["text"] == "Take low", "looking down: %s" % shared(dai, "look"))
    look(dai, -math.pi / 2, 0.25)
    check(shared(dai, "look")["text"] == "Take high", "looking up: %s" % shared(dai, "look"))
    press(dai)
    check(value(dai, "kit.items()") == ["high"], "it takes that one: %s" % value(dai, "kit.items()"))


def sounds_its_floor(dai, check):
    def heard(keys):
        since = len(dai.ok("state.events", kind="audio", limit=500)["events"])
        dai.ok("sim.step", ticks=40, hold=keys)
        return {(e["a"], e["b"]) for e in dai.ok("state.events", kind="audio", limit=500)["events"][since:]}

    stand(dai, 0, -5)
    look(dai, 0, 0)
    check(heard(["w"]) == {("step", "wood")}, "a floor with no material sounds like wood")
    check(heard([]) == set(), "standing still is silent")
    value(dai, "node.setStr(scene.find('Floor'), 'touch.material', 'stone')")
    check(heard(["s"]) == {("step", "stone")}, "the touch material of the floor picks the step")
    # the script's names must stay in step with the engine's list
    for material in ("metal", "wood", "stone", "earth", "snow"):
        value(dai, "node.setStr(scene.find('Floor'), 'touch.material', '%s')" % material)
        named = value(dai, "physics.matter(scene.find('Floor'))")
        check(named == material, "physics.matter says %s for %s" % (named, material))


def steps_with_its_feet(dai, check):
    """As many steps as the way needs, not as the clock says."""
    look(dai, 0, 0)

    def steps(keys, ticks):
        start = dai.ok("sim.step", ticks=1, hold=keys)["tick"]
        dai.ok("sim.step", ticks=ticks, hold=keys)
        heard = dai.ok("state.events", kind="audio", limit=500)["events"]
        return sum(1 for e in heard if e["a"] == "step" and e["tick"] > start)

    def metres_a_step(keys, ticks):
        stand(dai, 3, 8)
        dai.ok("sim.step", ticks=10, hold=keys)
        start = where(dai, "Player")[2]
        count = steps(keys, ticks)
        return (start - where(dai, "Player")[2]) / max(1, count), count

    sneaking, walking, running = (metres_a_step(*of) for of in ((["w", "c"], 240), (["w"], 150), (["w", "shift"], 100)))
    check(0.6 < sneaking[0] < walking[0] < running[0] < 2.1, "a faster walk takes longer steps: %s %s %s" % (sneaking, walking, running))
    check(sneaking[1] / 240 < walking[1] / 150 < running[1] / 100, "and more of them a second")
    stand(dai, -5.3, 7.05)
    look(dai, math.pi, 0)
    dai.ok("sim.step", ticks=20, hold=["w"])
    count = steps(["w"], 60)
    check(count == 0, "nobody walks against a wall: %d steps" % count)


def falls_along_a_wall(dai, check):
    value(dai, "node.setPos(scene.find('Player'), -5.3, 1.6, 7.05)")
    dai.ok("sim.step", ticks=45, hold=["w"])        # looks at the wall
    check(where(dai, "Player")[1] < 0.5, "pushing against a wall does not hold it up: %s" % where(dai, "Player"))


def hides(dai, check):
    stand(dai, -6, 5.6)
    look(dai, math.pi, 0)
    dai.ok("sim.step", ticks=30)
    check(shared(dai, "watcher")["sees"] is True, "the watcher sees somebody in the open")
    look(dai, math.pi, -0.7)
    press(dai)
    dai.ok("sim.step", ticks=5)
    check(value(dai, "store.get('run-inside')") == "true" and shared(dai, "watcher")["sees"] is False,
          "in the cupboard it does not: %s" % shared(dai, "watcher"))
    dai.ok("sim.step", ticks=30, hold=["w"])
    check(abs(where(dai, "Player")[2] - 7) < 0.05, "nobody walks out of it: %s" % where(dai, "Player"))
    check(shared(dai, "look")["text"] == "Get out", "the hint is the way out: %s" % shared(dai, "look"))
    press(dai)
    dai.ok("sim.step", ticks=5)
    check(value(dai, "store.get('run-inside')") == "false" and abs(where(dai, "Player")[2] - 5.6) < 0.1,
          "used again it stands where it came from: %s" % where(dai, "Player"))


def first_person_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "EyeRoom")
    build_room(dai, project)
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=10)
    looks_and_walks(dai, check)
    ducks(dai, check)
    uses_what_it_looks_at(dai, check)
    hides(dai, check)
    sounds_its_floor(dai, check)
    steps_with_its_feet(dai, check)
    falls_along_a_wall(dai, check)
    check(dai.ok("state.errors")["errors"] == [], "no script errors in first person: %s" % dai.ok("state.errors"))
    dai.ok("sim.stop")

"""Riding moving floors and the parts built on it (kit.lift, kit.gangway, kit.valve,
float.*), driven through build/dai. Alone: python3 tests/agent_moving.py [dai]."""
import json
import math
import os
import sys
import tempfile

LIMIT = 0.01        # metres a rider may be off its floor
CRATES = ((1.5, 1.5), (-1.5, 1.5), (1.5, -1.5))
HALF = 1.2          # middle of the hero capsule above its feet (size y = 1.8 plus the caps)

# The floor records where every rider is in its own frame and how far that drifts.
MOVER_JS = """var t = 0, rest = null, worst = {};
var riders = ["Hero", "Crate0", "Crate1", "Crate2"];
function moveFloors() {
    t = Math.max(0, game.tick() / 60 - 1);
    %s
}
function rock(pitch, roll) {
    var a = pitch * Math.PI / 360, b = roll * Math.PI / 360;
    node.setRot(+self, Math.sin(a) * Math.cos(b), -Math.sin(a) * Math.sin(b), Math.cos(a) * Math.sin(b),
                Math.cos(a) * Math.cos(b));
}
// The hero stays upright: what rides is where its round underside touches the deck.
function touch(n, name) {
    var p = node.getPos(n), q = node.getRot(+self);
    if (name !== "Hero") return p;
    var up = [2 * (q[0] * q[1] - q[3] * q[2]), 1 - 2 * (q[0] * q[0] + q[2] * q[2]),
              2 * (q[1] * q[2] + q[3] * q[0])];
    return [p[0] - 0.3 * up[0], p[1] - 0.9 - 0.3 * up[1], p[2] - 0.3 * up[2]];
}
function local(name) {
    var p = touch(+scene.find(name), name), o = node.getPos(+self), q = node.getRot(+self);
    var x = p[0] - o[0], y = p[1] - o[1], z = p[2] - o[2];
    var ux = -q[0], uy = -q[1], uz = -q[2], w = q[3];
    var cx = uy * z - uz * y, cy = uz * x - ux * z, cz = ux * y - uy * x;
    return [x + 2 * (w * cx + uy * cz - uz * cy), y + 2 * (w * cy + uz * cx - ux * cz),
            z + 2 * (w * cz + ux * cy - uy * cx)];
}
function frame() {
    if (game.tick() < 45) return;
    var now = riders.map(local);
    if (!rest) rest = now;
    now.forEach(function (p, i) {
        var off = Math.hypot(p[0] - rest[i][0], p[1] - rest[i][1], p[2] - rest[i][2]);
        worst[riders[i]] = Math.max(worst[riders[i]] || 0, off);
    });
    store.set("run-worst", JSON.stringify(worst));
    store.set("run-height", "" + node.getPos(+self)[1]);
}
"""

# name -> (body of moveFloors, seconds, start height)
RIDES = {
    "down 65 m at 6 m/s": ("self.transform.position.y = Math.max(65 - 6 * t, 0);", 13, 65),
    "up 65 m at 6 m/s": ("self.transform.position.y = Math.min(6 * t, 65);", 13, 0),
    "sideways 2 m/s": ("self.transform.position.x = Math.min(2 * t, 8);", 6, 0),
    "turning 30 deg/s": ("kit.turn(self, Math.PI / 6 * Math.min(t, 6), 0);", 8, 0),
    "rocking 15 deg": ("rock(15 * Math.sin(t * 1.3), 9 * Math.sin(t * 0.9));\n"
                       "    self.transform.position.y = 0.5 * Math.sin(t * 1.1);", 12, 0),
    "driven by velocity": ("self.velocity = (t > 0 && t < 4) ? [2, 0, 0] : [0, 0, 0];", 6, 0),
}


def add(dai, project, name, size, position, motion="static", **more):
    dai.ok("scene.add", project=project, name=name, size=size, position=position, motion=motion, **more)


def build_ride(dai, project, body, height, kinematic):
    dai.ok("project.create", path=project)
    add(dai, project, "Deck", [6, 0.4, 6], [0, height - 0.2, 0], "kinematic" if kinematic else "static")
    add(dai, project, "Hero", [0.6, 1.8, 0.6], [0, height + HALF, 0], "dynamic", kind="capsule")
    for i, (x, z) in enumerate(CRATES):
        add(dai, project, "Crate%d" % i, [0.6, 0.6, 0.6], [x, height + 0.3, z], "dynamic")
    dai.ok("script.write", project=project, path="deck.js", source=MOVER_JS % body, attach="Deck")
    dai.ok("script.write", project=project, path="hero.js", attach="Hero",
           source="function frame() { kit.walk(self, { speed: 4 }); }")


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def rides(dai, check, out_dir):
    wanted = os.environ.get("DAI_RIDE", "")
    for number, (name, (body, seconds, height)) in enumerate(RIDES.items()):
        if wanted not in name:
            continue
        project = os.path.join(out_dir, "Ride%d" % number)
        build_ride(dai, project, body, height, "velocity" in body)
        dai.ok("sim.start", project=project)
        end = dai.ok("sim.step", ticks=60 * seconds)["tick"]
        worst = value(dai, 'store.get("run-worst")')
        worst = {k: 1e9 if v is None else v for k, v in json.loads(worst or "{}").items()}
        print("  %-20s worst offset in mm: %s" % (name, {k: round(v * 1000, 1) for k, v in worst.items()}))
        check(len(worst) == 4 and max(worst.values()) < LIMIT, "%s: riders stay put: %s" % (name, worst))
        first = dai.ok("sim.seek", tick=end)
        dai.ok("sim.seek", tick=end // 2)
        again = dai.ok("sim.seek", tick=end)
        check(first["checksum"] == again["checksum"], "%s: replay and rewind give the same state" % name)


def scene(dai, out_dir, name, nodes, scripts):
    """nodes: (name, size, position, motion, more); scripts: (file, node, source)."""
    project = os.path.join(out_dir, name)
    dai.ok("project.create", path=project)
    for node, size, position, motion, more in nodes:
        add(dai, project, node, size, position, motion, **more)
    for path, node, source in scripts:
        dai.ok("script.write", project=project, path=path, source=source, attach=node)
    dai.ok("sim.start", project=project)


def where(dai, name):
    return dai.ok("state.query", nodes=[name])["nodes"][0]["pos"]


def hero(floor_top):
    return ("Hero", [0.6, 1.8, 0.6], [0, floor_top + HALF, 0], "dynamic", {"kind": "capsule"})


WALKER = ("hero.js", "Hero", "function frame() { kit.walk(self, { speed: 4, jump: 5 }); }")


def jumping_keeps_momentum(dai, check, out_dir):
    scene(dai, out_dir, "Jump", [("Deck", [40, 0.4, 6], [0, -0.2, 0], "static", {}), hero(0)], [
        ("deck.js", "Deck", "function moveFloors() { self.transform.position.x = 3 * game.tick() / 60; }"), WALKER])
    dai.ok("sim.step", ticks=60)
    before = where(dai, "Hero")[0]
    dai.ok("sim.step", ticks=1, hold=["space"])
    dai.ok("sim.step", ticks=30)
    air = where(dai, "Hero")
    check(air[1] > HALF + 0.3 and abs(air[0] - before - 3 * 31 / 60) < 0.15, "a jump keeps the deck's speed: %s %s" % (before, air))
    dai.ok("sim.step", ticks=90)
    landed = where(dai, "Hero")[0]
    dai.ok("sim.step", ticks=60)
    check(abs(where(dai, "Hero")[0] - landed - 3) < 0.02, "rides again after landing")


def lift(dai, check, out_dir):
    deck = """function moveFloors() {
    var at = kit.lift(self, { floors: [{ name: "Deck", y: 0 }, { name: "Deep", y: -65 }], speed: 6, accel: 2,
                              doors: [{ node: scene.find("Door"), slide: [2, 0, 0] }],
                              powered: game.tick() < 300 || game.tick() > 420 });
    store.set("run-lift", JSON.stringify(at));
    if (game.tick() === 60) kit.liftCall(self, 1);
}"""
    scene(dai, out_dir, "Lift", [("Deck", [6, 0.4, 6], [0, 0, 0], "static", {}),
                                 ("Door", [2, 2, 0.1], [0, 1.2, 3.1], "static", {}), hero(0.2)],
          [("deck.js", "Deck", deck), WALKER])
    state = lambda: json.loads(value(dai, 'store.get("run-lift")'))
    dai.ok("sim.step", ticks=200)
    check(state()["open"] == 0 and state()["y"] < 0, "doors shut, then it leaves: %s" % state())
    dai.ok("sim.step", ticks=200)
    halted = state()["y"]
    dai.ok("sim.step", ticks=15)
    check(state()["speed"] == 0 and state()["y"] == halted and -65 < halted < -1, "no power, no motion: %s" % state())
    dai.ok("sim.step", ticks=900)
    rider, door = where(dai, "Hero"), where(dai, "Door")
    check(state()["y"] == -65 and state()["open"] == 1, "arrives with open doors: %s" % state())
    check(abs(rider[1] - (-65 + 0.2 + HALF)) < 0.05, "the rider arrives with it: %s" % rider)
    check(abs(door[1] - (1.2 - 65)) < 0.05 and abs(door[0] - 2) < 0.05, "cabin door rode and opened: %s" % door)


def gangway_and_valve(dai, check, out_dir):
    planks = """var planks;
function moveFloors() {
    planks = planks || [0, 1, 2].map(function (i) { return scene.find("Plank" + i); });
    store.set("run-drop", "" + kit.gangway(self, planks, { sag: 0.06 }));
}
function frame() { kit.valve(scene.find("Wheel"), { seconds: 1, flag: "open" }); }"""
    nodes = [("Plank%d" % i, [1.2, 0.2, 1], [0, -0.1, i - 1], "static", {}) for i in range(3)]
    nodes += [("Wheel", [0.6, 0.6, 0.1], [0, 1.5, -1.6], "static", {}), hero(0)]
    scene(dai, out_dir, "Gangway", nodes, [("planks.js", "Plank0", planks), (
        "hero.js", "Hero", "function frame() { kit.walk(self, { speed: 2 }); kit.use(self, { eyes: 0.3 }); }")])
    dai.ok("sim.step", ticks=90)
    plank, rider = where(dai, "Plank1"), where(dai, "Hero")
    check(-0.19 < plank[1] < -0.13, "the plank gives under the weight: %s" % plank)
    check(abs(rider[1] - plank[1] - 0.1 - HALF) < 0.02, "and the rider with it: %s %s" % (rider, plank))
    dai.ok("sim.step", ticks=30, hold=["e"])
    check(value(dai, 'kit.flag("open")') is False, "half turned is not open")
    dai.ok("sim.step", ticks=5)
    dai.ok("sim.step", ticks=40, hold=["e"])
    check(value(dai, 'kit.flag("open")') is True, "the turned half is kept")


def floating(dai, check, out_dir):
    project = os.path.join(out_dir, "Float")
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Sea", kind="water", position=[0, 0, 0], size=[100, 10, 100])
    for name, x, motion in (("Boat", 0, "static"), ("Barrel", 8, "dynamic")):
        add(dai, project, name, [4, 1, 4] if name == "Boat" else [1, 1, 1], [x, 2, 0], motion,
            props={"float.enabled": 1})
    add(dai, project, "Hero", [0.6, 1.8, 0.6], [0, 4, 0], "dynamic", kind="capsule")
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=600)
    boat, barrel, rider = where(dai, "Boat"), where(dai, "Barrel"), where(dai, "Hero")
    check(abs(boat[1]) < 0.05, "the boat floats half under: %s" % boat)
    check(abs(barrel[1]) < 0.1, "the loose barrel floats: %s" % barrel)
    check(abs(rider[1] - boat[1] - 0.5 - HALF) < 0.02, "and can be stood on: %s" % rider)
    value(dai, "node.setPos(scene.find('Boat'), 0.5, 3, -0.5)")
    dai.ok("sim.step", ticks=2)
    steered = where(dai, "Boat")
    check(abs(steered[0] - 0.5) < 0.01 and abs(steered[2] + 0.5) < 0.01, "a script steers the boat: %s" % steered)
    check(abs(steered[1] - boat[1]) < 0.05, "how high it rides stays the water's: %s" % steered)


def parts_do_not_push(dai, check, out_dir):
    scene(dai, out_dir, "Parts", [("Floor", [20, 1, 20], [0, -0.5, 0], "static", {}),
                                  ("Cart", [1, 1, 1], [0, 0.5, 0], "dynamic", {}),
                                  ("Load", [0.5, 0.5, 0.5], [0, 0.6, 0], "static", {"parent": "Cart"})], [])
    dai.ok("sim.step", ticks=120)
    cart, load = where(dai, "Cart"), where(dai, "Load")
    check(math.dist(cart, [0, 0.5, 0]) < 0.02, "a solid part does not push its parent: %s" % cart)
    dai.ok("script.eval", code='body.setVel(scene.find("Cart"), 3, 0, 0)')
    dai.ok("sim.step", ticks=20)
    cart, load = where(dai, "Cart"), where(dai, "Load")
    check(cart[0] > 0.3 and math.dist([cart[0], cart[1] + 0.6, cart[2]], load) < 0.02,
          "and goes with it: %s %s" % (cart, load))


def view_turns_with_the_floor(dai, check, out_dir):
    scene(dai, out_dir, "Turn", [("Deck", [6, 0.4, 6], [0, -0.2, 0], "static", {}), hero(0)], [
        ("deck.js", "Deck", "function moveFloors() { var a = game.tick() / 60 * Math.PI / 12;"
                            " node.setRot(+self, 0, Math.sin(a / 2), 0, Math.cos(a / 2)); }"),
        ("hero.js", "Hero", 'function frame() { var me = kit.firstPerson(self, {}); store.set("run-yaw", "" + me.yaw); }')])
    dai.ok("sim.step", ticks=10)
    start = float(value(dai, 'store.get("run-yaw")'))
    dai.ok("sim.step", ticks=120)
    turned = float(value(dai, 'store.get("run-yaw")')) - start
    check(abs(turned - math.pi / 6) < 0.01, "the view turns with the floor: %s" % turned)


def pried_hinge_door(dai, check, out_dir):
    door = ('function frame() { store.set("run-open", "" + kit.door(self, { hinge: { axis: "y", degrees: 100 },'
            ' needs: "crowbar", hold: 1, open: "Pry open" })); }')
    scene(dai, out_dir, "Pry", [("Floor", [8, 1, 8], [0, -0.5, 0], "static", {}), hero(0),
                                ("Door", [1.2, 2.2, 0.1], [0, 1.1, -1.5], "kinematic", {})],
          [("door.js", "Door", door), ("hero.js", "Hero", "function frame() { kit.use(self, {}); }")])
    dai.ok("sim.step", ticks=10)
    dai.ok("sim.step", ticks=90, hold=["e"])
    check(value(dai, 'store.get("run-open")') == "false", "stays shut without the crowbar")
    dai.ok("script.eval", code='kit.give("crowbar")')
    dai.ok("sim.step", ticks=5)
    dai.ok("sim.step", ticks=30, hold=["e"])
    check(value(dai, 'store.get("run-open")') == "false", "half a second does not pry it")
    dai.ok("sim.step", ticks=5)
    dai.ok("sim.step", ticks=70, hold=["e"])
    check(value(dai, 'store.get("run-open")') == "true", "held long enough it gives way")
    dai.ok("sim.step", ticks=60)
    turn = value(dai, 'node.getRot(+scene.find("Door"))[1]')
    check(abs(turn - math.sin(math.radians(50))) < 0.01, "and swings on its hinge: %s" % turn)


def creature_rides(dai, check, out_dir):
    guard = 'function frame() { kit.enemy(self, { target: scene.find("Far"), sight: 0.1, speed: 0.01 }); }'
    scene(dai, out_dir, "Guard", [("Deck", [6, 0.4, 6], [0, -0.2, 0], "static", {}),
                                  ("Guard", [0.6, 1.8, 0.6], [0, HALF, 0], "dynamic", {"kind": "capsule"}),
                                  ("Far", [1, 1, 1], [200, 0, 0], "static", {})],
          [("deck.js", "Deck", "function moveFloors() { self.transform.position.x = Math.min(2 * game.tick() / 60, 8); }"),
           ("guard.js", "Guard", guard)])
    dai.ok("sim.step", ticks=300)
    at = where(dai, "Guard")
    check(math.dist(at, [8, HALF, 0]) < 0.1, "a creature rides along: %s" % at)


def stack_falls_asleep(dai, check, out_dir):
    """Crates on crates come to a full stop; awake ones cost physics time in every tick of a game."""
    project = os.path.join(out_dir, "Stack")
    dai.ok("project.create", path=project)
    add(dai, project, "Floor", [40, 1, 40], [3.7, -0.5, -8.3])
    crates = ["Box%d" % i for i in range(4)]
    for i, name in enumerate(crates):
        add(dai, project, name, [1, 1, 1], [0.3, 0.5 + i, 0.2], motion="dynamic")
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=300)
    speeds = [n["vel"] for n in dai.ok("state.query", nodes=crates, detail=True)["nodes"]]
    check(all(v == [0, 0, 0] for v in speeds), "a stack of crates sleeps: %s" % speeds)


PARTS = (rides, jumping_keeps_momentum, lift, gangway_and_valve, floating, parts_do_not_push,
         view_turns_with_the_floor, pried_hinge_door, creature_rides, stack_falls_asleep)


def moving_checks(dai, check, out_dir, only=()):
    for part in PARTS:
        if not only or part.__name__ in only:
            part(dai, check, out_dir)


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    if len(sys.argv) < 2:
        sys.argv.append(os.path.join(here, "..", "build", "dai"))
    sys.path.insert(0, here)
    import test_agent
    with tempfile.TemporaryDirectory() as out:
        session = test_agent.Dai()
        moving_checks(session, test_agent.check, out, sys.argv[2:])
        session.p.kill()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

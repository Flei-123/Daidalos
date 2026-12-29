"""A course where every goal of a walker is reachable by one kind of way only,
used by tests/agent_figures.py and for pictures of the movements."""
import json
import os

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
RECIPES = {"Walker": "examples/models/explorer.json", "Crawler": "examples/models/figures/crawler.json"}

# name, size, position: floors and islands. Everything not touching needs a way.
BLOCKS = [
    ("Ground", [20, 1, 10], [0, -0.5, 0]),
    ("Deck", [4, 1.6, 5], [12, 0.8, 0.5]),
    ("Tower", [3, 3, 3], [-8.5, 1.5, -3.5]),
    ("Island", [3, 1, 3], [-1.5, -0.5, 8.5]),
    ("Block", [3, 1.2, 2], [4.5, 0.6, -4]),
    ("VentRoom", [3, 1, 3], [1.5, -0.5, -8.5]),
    ("LiftTop", [3, 0.4, 2], [13.5, 2.8, -4]),
]
STEPS, RISE, RUN, STAIRS_FROM = 8, 0.2, 0.3, 7.6

# kind, points in the world, further properties
WAYS = {
    "Stairs": ("stairs", [[STAIRS_FROM - 0.2, 0, 1], [STAIRS_FROM + RISE, RISE, 1],
                          [STAIRS_FROM + STEPS * RUN, STEPS * RISE, 1], [10.4, STEPS * RISE, 1]], {}),
    "Ladder": ("ladder", [[-6.6, 0, -3.5], [-6.6, 3, -3.5], [-7.6, 3, -3.5]], {}),
    "Jump": ("jump", [[-1.5, 0, 4.6], [-1.5, 0, 7.6]], {}),
    "Ledge": ("ledge", [[4.5, 0, -2.6], [4.5, 1.2, -2.6], [4.5, 1.2, -3.5]], {}),
    "Vent": ("vent", [[1.5, 0, -4.6], [1.5, 0, -7.6]], {"way.height": 0.9}),
    "LiftWay": ("lift", [[9.3, 0, -4], [11, 0, -4], [11, 3, -4], [12.8, 3, -4]], {"way.lift": "Car"}),
}

# size, start, what it may use, the places it walks to in turn
WALKERS = {
    "Walker": {"size": [0.5, 1.8, 0.5], "start": [-3, 1.15, 1], "speed": 2.2,
               "can": ["stairs", "ladder", "jump", "ledge", "lift"],
               "goals": [[12, 1.6, 1], [-8.5, 3, -3.5], [0, 0, 1], [-1.5, 0, 9], [4.5, 1.2, -4],
                         [13.8, 3, -4], [-3, 0, 1]]},
    "Crawler": {"size": [0.5, 0.5, 0.5], "start": [3, 0.5, 2], "speed": 1.6,
                "can": ["stairs", "ladder", "vent"],
                "goals": [[1.5, 0, -8.8], [12, 1.6, 2], [-9, 3, -3], [3, 0, 2]]},
}

FIGURES = {
    "Walker": {"legs": [{"bones": ["thigh_l", "knee_l", "ankle_l"], "at": [-0.12, 0]},
                        {"bones": ["thigh_r", "knee_r", "ankle_r"], "at": [0.12, 0]}],
               "hands": [{"bones": ["shoulder_l", "elbow_l", "wrist_l"], "at": [-0.2, 0.55, -0.3]},
                         {"bones": ["shoulder_r", "elbow_r", "wrist_r"], "at": [0.2, 0.55, -0.3]}],
               "head": "head", "clip": "walk", "sole": 0.12, "origin": -1.15, "stride": 0.55},
    "Crawler": {"legs": [{"bones": ["shoulder_l", "elbow_l", "wrist_l"], "at": [-0.4, -0.4]},
                         {"bones": ["shoulder_r", "elbow_r", "wrist_r"], "at": [0.4, -0.4]}],
                "head": "head", "clip": "idle", "sole": 0.09, "origin": -0.5, "stride": 0.35,
                "lift": 0.08},
}

WALKER_JS = """
var NAME = %(name)s, PLAN = %(plan)s, BODY = %(figure)s;
var trip = { goal: 0, arrived: 0, since: 0, longest: 0, ways: {}, high: 0, drawn: 0, above: 0, slid: 0, feet: [] };
function frame() {
    var state_ = kit.goTo(self, PLAN.goals[trip.goal], { speed: PLAN.speed, can: PLAN.can,
                                                         height: PLAN.size[1], reach: 0.5 });
    var way = kit.way(self);
    if (way && !trip.ways[way.kind]) trip.ways[way.kind] = game.tick();
    BODY.look = [0, 1.5, 0];
    kit.figure(self, BODY);
    measure(way);
    trip.since += state.dt;
    trip.longest = Math.max(trip.longest, trip.since);
    if (state_ === "there") {
        trip.goal = (trip.goal + 1) %% PLAN.goals.length;
        trip.arrived++;
        trip.since = 0;
    }
    store.set("run-" + NAME, JSON.stringify({ arrived: trip.arrived, longest: trip.longest, goal: trip.goal,
        ways: trip.ways, high: trip.high, drawn: trip.drawn, above: trip.above, slid: trip.slid }));
}
// Planted feet away from ladders and leaps: height over the ground and movement while planted.
function measure(way) {
    var feet = kit.figureFeet(self);
    // A hop has no planted foot to speak of.
    if ((way && way.posture !== "walk") || Math.abs(body.getVel(self)[1]) > 0.3) { trip.feet = []; return; }
    feet.forEach(function (foot, i) {
        var before = trip.feet[i];
        if (!foot.down) return;
        trip.above = Math.max(trip.above, Math.abs(foot.above));
        trip.drawn = Math.max(trip.drawn, jointGap(i, foot.point));
        if (before && before.down)
            trip.slid = Math.max(trip.slid, Math.hypot(foot.point[0] - before.point[0],
                                                       foot.point[2] - before.point[2]));
    });
    trip.feet = feet;
    if (way && way.kind === "stairs") carriedTooHigh(feet);
}
// How far the drawn ankle (or wrist) is from where the planted foot wants it.
function jointGap(i, point) {
    var at = kit.figureJoint(self, BODY.legs[i].bones[2]);
    return Math.hypot(at[0] - point[0], at[1] - BODY.sole - point[1], at[2] - point[2]);
}
// How far the soles of the body hang over its highest planted foot on a stair.
function carriedTooHigh(feet) {
    var planted = feet.filter(function (f) { return f.down; }).map(function (f) { return f.point[1]; });
    if (!planted.length) return;
    var base = node.getPos(+self)[1] + BODY.origin;
    trip.high = Math.max(trip.high, base - Math.max.apply(null, planted));
}
"""

CAR_JS = """
function moveFloors() {
    kit.lift(self, { floors: [{ y: -0.1, name: "0" }, { y: 2.9, name: "1" }], powered: true });
}
"""


def add(dai, project, name, size, position, motion="static", **more):
    dai.ok("scene.add", project=project, name=name, size=size, position=position, motion=motion, **more)


def build_ground(dai, project):
    for name, size, position in BLOCKS:
        add(dai, project, name, size, position)
    for i in range(STEPS):
        height = RISE * (i + 1)
        add(dai, project, "Step%d" % i, [RUN, height, 2], [STAIRS_FROM + RUN * i + RUN / 2, height / 2, 1])
    add(dai, project, "Car", [2, 0.2, 2], [11, -0.1, -4], "kinematic")
    dai.ok("script.write", project=project, path="car.js", source=CAR_JS, attach="Car")


def build_ways(dai, project):
    for name, (kind, points, more) in WAYS.items():
        props = {"way.kind": kind, "way.points": ", ".join("%g %g %g" % tuple(p) for p in points)}
        props.update(more)
        # A way is data only: an empty node at the origin, so its points are world points.
        dai.ok("scene.add", project=project, name=name, kind="empty", position=[0, 0, 0], props=props)


def build_walkers(dai, project, names):
    for name in names:
        plan, model = WALKERS[name], name.lower() + ".glb"
        os.makedirs(os.path.join(project, "assets"), exist_ok=True)
        dai.ok("model.build", recipe=os.path.join(ROOT, RECIPES[name]),
               out=os.path.join(project, "assets", model))
        add(dai, project, name, plan["size"], plan["start"], "dynamic", kind="capsule",
            props={"node.asset": model})
        source = WALKER_JS % {"name": json.dumps(name), "plan": json.dumps(plan),
                              "figure": json.dumps(FIGURES[name])}
        dai.ok("script.write", project=project, path=name.lower() + ".js", source=source, attach=name)


def build_course(dai, project, names=("Walker", "Crawler")):
    dai.ok("project.create", path=project)
    build_ground(dai, project)
    build_ways(dai, project)
    build_walkers(dai, project, names)

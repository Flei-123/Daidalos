"""kit.melee, kit.hitZone, kit.gun, kit.cruise and kit.director, each in a small
scene (part of tests/agent_figures.py)."""
import json
import math
import os

from figure_course import add

LEAPER_JS = """
function frame() {
    var fight = kit.melee(self, { target: scene.find("Hero"), range: 3, limit: 4 });
    store.set("run-fight", fight.state);
    if (fight.lost) store.set("run-lost", "yes");
}
"""

GUN_JS = """
var shots = [];
function frame() {
    var dummy = scene.find("Dummy"), zones = {};
    zones[+dummy] = [{ name: "head", at: [0, 0.6, 0], radius: 0.35, factor: 4 }];
    var gun = kit.gun("rifle", { from: [0, 1.6, 0], direction: [0, 0, -1], zones: zones, clip: 2, reserve: 1,
                                 trigger: input.key("f"), reload: input.key("r"), ignore: self });
    if (gun.fired) shots.push(gun.hit ? gun.hit.zone + ":" + gun.hit.damage : "miss");
    store.set("run-gun", JSON.stringify({ shots: shots, ammo: gun.ammo, reserve: gun.reserve, empty: gun.empty }));
}
"""

WHALE_JS = """
function frame() {
    var cruise = kit.cruise(self, { path: [[0, -5, -20], [20, -5, 0]], loop: false, speed: 4, turn: 0.8 });
    store.set("run-swim", JSON.stringify(cruise));
}
"""

DIRECTOR_JS = """
var played = [], moods = [];
function frame() {
    var d = kit.director({ player: self, gap: [1, 2], calmTime: 2, attackTime: 2, seed: %d,
                           hints: [{ name: "knock" }, { name: "drip" }, { name: "shadow" }],
                           attacks: [{ name: "leap", tension: 0.4 }, { name: "grab", tension: 0.4 }],
                           decay: 0.2 });
    if (d.scare) played.push(d.scare);
    if (moods[moods.length - 1] !== d.mood) moods.push(d.mood);
    store.set("run-director", JSON.stringify({ played: played, moods: moods }));
}
"""


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def where(dai, name):
    return dai.ok("state.query", nodes=[name])["nodes"][0]["pos"]


def start(dai, out_dir, name, nodes, scripts):
    project = os.path.join(out_dir, name)
    dai.ok("project.create", path=project)
    add(dai, project, "Floor", [40, 1, 40], [0, -0.5, 0])
    for node in nodes:
        add(dai, project, *node)
    for path, attach, source in scripts:
        dai.ok("script.write", project=project, path=path, source=source, attach=attach)
    dai.ok("sim.start", project=project)


def struggle(dai, check):
    """Hammer the key until the attacker lets go."""
    for _ in range(12):
        dai.ok("sim.step", ticks=3, hold=["space"])
        dai.ok("sim.step", ticks=3)


def melee(dai, check, out_dir):
    start(dai, out_dir, "Fight",
          [("Hero", [0.6, 1.8, 0.6], [0, 0.9, 0], "dynamic"), ("Thing", [0.5, 0.5, 0.5], [0, 0.25, -2.5], "dynamic")],
          [("thing.js", "Thing", LEAPER_JS), ("hero.js", "Hero", "function frame() { kit.walk(self, {speed: 3}); }")])
    dai.ok("sim.step", ticks=40)
    check(value(dai, "store.get('run-fight')") == "holding", "it leaps and clings: %s" % value(dai, "store.get('run-fight')"))
    before = where(dai, "Hero")
    dai.ok("sim.step", ticks=30, hold=["w"])
    check(math.dist(before, where(dai, "Hero")) < 0.1, "whoever is held does not walk")
    struggle(dai, check)
    check(value(dai, "store.get('run-fight')") == "thrown" and value(dai, "store.get('run-lost')") is None,
          "hammering the key throws it off: %s" % value(dai, "store.get('run-fight')"))
    dai.ok("sim.step", ticks=30)
    check(math.dist(where(dai, "Hero"), where(dai, "Thing")) > 1, "it lands away from the player")
    dai.ok("sim.start", project=os.path.join(out_dir, "Fight"))
    dai.ok("sim.step", ticks=300)
    check(value(dai, "store.get('run-lost')") == "yes", "without fighting back it wins")


def gun(dai, check, out_dir):
    start(dai, out_dir, "Range", [("Shooter", [0.6, 0.6, 0.6], [0, 0.3, 1], "static"),
                                  ("Dummy", [0.6, 2, 0.6], [0, 1, -8], "static")],
          [("gun.js", "Shooter", GUN_JS)])

    def pull(key="f", ticks=20):
        dai.ok("sim.step", ticks=2, hold=[key])
        dai.ok("sim.step", ticks=ticks)
        return json.loads(value(dai, "store.get('run-gun')"))

    seen = pull()
    check(seen["shots"] == ["head:40"] and seen["ammo"] == 1, "a hit in the head counts four times: %s" % seen)
    pull()
    seen = pull()
    check(len(seen["shots"]) == 2 and seen["ammo"] == 0, "an empty gun does not shoot: %s" % seen)
    seen = pull("r", 120)
    check(seen["ammo"] == 1 and seen["reserve"] == 0, "reloading takes what is left: %s" % seen)


def swim(dai, check, out_dir):
    start(dai, out_dir, "Deep", [("Whale", [2, 2, 8], [0, -5, 0], "kinematic")], [("whale.js", "Whale", WHALE_JS)])
    dai.ok("sim.step", ticks=60 * 4)
    check(math.dist(where(dai, "Whale"), [0, -5, -16]) < 1, "it swims its path: %s" % where(dai, "Whale"))
    dai.ok("sim.step", ticks=60 * 20)
    seen = json.loads(value(dai, "store.get('run-swim')"))
    check(seen["done"] and math.dist(where(dai, "Whale"), [20, -5, 0]) < 3,
          "and arrives in wide turns: %s %s" % (seen, where(dai, "Whale")))


def director(dai, check, out_dir):
    def run(name, seed):
        start(dai, out_dir, name, [("Hero", [0.6, 1.8, 0.6], [0, 0.9, 0], "dynamic")],
              [("director.js", "Hero", DIRECTOR_JS % seed)])
        dai.ok("sim.step", ticks=60 * 60)
        return json.loads(value(dai, "store.get('run-director')"))

    first = run("Night", 7)
    played = first["played"]
    check(all(a != b for a, b in zip(played, played[1:])), "no scare twice in a row: %s" % played)
    check({"calm", "hint", "attack"} <= set(first["moods"]), "quiet, hints and attacks: %s" % first["moods"])
    check({"leap", "grab"} & set(played), "attacks are played: %s" % played)
    dai.ok("sim.seek", tick=600)
    dai.ok("sim.seek", tick=3600)
    check(json.loads(value(dai, "store.get('run-director')")) == first, "a replay plays the same night")
    check(run("Again", 7) == first, "the same seed gives the same night")


DECK_JS = "function moveFloors() { self.transform.position.x = Math.min(1.5 * game.tick() / 60, 12); }"

CROSSER_JS = """
function frame() {
    var deck = node.getPos(scene.find("Deck"));
    store.set("run-cross", kit.goTo(self, [deck[0] + 3, 1.2, 0], { speed: 1.5, reach: 0.4 }));
}
"""


def moving_floor(dai, check, out_dir):
    project = os.path.join(out_dir, "Barge")
    start(dai, out_dir, "Barge", [], [])
    add(dai, project, "Deck", [10, 0.4, 8], [0, 1, 0], "kinematic")
    add(dai, project, "Bulkhead", [0.4, 2, 5], [0, 2.2, -1.5], parent="Deck")
    add(dai, project, "Crosser", [0.6, 1.8, 0.6], [-3, 2.1, 0], "dynamic", kind="capsule")
    dai.ok("script.write", project=project, path="deck.js", source=DECK_JS, attach="Deck")
    dai.ok("script.write", project=project, path="crosser.js", source=CROSSER_JS, attach="Crosser")
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=60 * 12)
    deck, at = where(dai, "Deck"), where(dai, "Crosser")
    check(value(dai, "store.get('run-cross')") == "there" and math.dist([at[0] - deck[0], at[2]], [3, 0]) < 0.6,
          "it finds its way round a wall on a floor that moves: %s on %s" % (at, deck))


RIDER_JS = """
function frame() {
    store.set("run-rider", kit.goTo(self, [8, 3, 0], { speed: 2, can: ["lift"], height: 1.8, reach: 0.5 }));
}
"""

CAR_JS = """
function moveFloors() {
    kit.lift(self, { floors: [{ y: -0.1, name: "0" }, { y: 2.9, name: "1" }] });
}
"""


def dead_lift(dai, check, out_dir):
    for name, off in (("Lit", 0), ("Dark", 1)):
        project = os.path.join(out_dir, name)
        start(dai, out_dir, name, [], [])
        add(dai, project, "Top", [6, 0.4, 2], [9, 2.8, 0])
        add(dai, project, "Generator", [1, 1, 1], [-8, 0.5, 8], props={"power.supply": 100, "power.off": off})
        add(dai, project, "Car", [2, 0.2, 2], [5, -0.1, 0], "kinematic",
            props={"power.from": "Generator", "power.load": 1})
        dai.ok("scene.add", project=project, name="LiftWay", kind="empty", position=[0, 0, 0],
               props={"way.kind": "lift", "way.lift": "Car", "way.points": "3.3 0 0, 5 0 0, 5 3 0, 7 3 0"})
        add(dai, project, "Rider", [0.5, 1.8, 0.5], [0, 0.9, 0], "dynamic", kind="capsule")
        dai.ok("script.write", project=project, path="car.js", source=CAR_JS, attach="Car")
        dai.ok("script.write", project=project, path="rider.js", source=RIDER_JS, attach="Rider")
        dai.ok("sim.start", project=project)
        dai.ok("sim.step", ticks=60 * 20)
        seen, at = value(dai, "store.get('run-rider')"), where(dai, "Rider")
        wanted = ("blocked", at[1] < 1.5) if off else ("there", at[1] > 3)
        check(seen == wanted[0] and wanted[1], "%s lift: %s %s" % (name, seen, at))

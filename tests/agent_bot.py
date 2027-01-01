"""The goal bot through examples/night_watch: it wins the level, reports the
broken one, and the example's guard behaves. Built and played through build/dai."""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "examples", "night_watch", "build.py")


def build(dai_bin, out, *options):
    environment = dict(os.environ, DAI_BIN=dai_bin)
    subprocess.run([sys.executable, BUILD, out, *options], env=environment, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def play(dai, project, **args):
    found = dai.ok("playtest", project=project, styles=["goal"], ticks=3600, **args)
    return found["runs"][0], found["findings"]


def wins(dai, check, project):
    run, findings = play(dai, project)
    check(run["outcome"] == "won" and findings == [], "the bot plays it through: %s %s" % (run, findings))
    named, findings = play(dai, project, goals=["Stairs", "WayOut"])
    check(named["outcome"] == "won" and named.get("goals_reached", 0) >= 1 and findings == [],
          "also with named goals: %s %s" % (named, findings))
    again, _ = play(dai, project)
    check(again["ticks"] == run["ticks"], "the same run every time: %s %s" % (run["ticks"], again["ticks"]))


def reports_broken(dai, check, project, out_dir):
    run, findings = play(dai, project, out=os.path.join(out_dir, "broken-findings"))
    kinds = [f["kind"] for f in findings]
    check(run["outcome"] != "won" and kinds == ["unreachable"], "a caged key is reported: %s %s" % (run, findings))
    found = findings[0] if findings else {}
    check("LockedDoor" in found.get("message", "") and "'key'" in found.get("message", ""),
          "it says what is missing: %s" % found.get("message"))
    check(found.get("tick", 0) > 0 and os.path.exists(found.get("picture", "")), "with tick and picture: %s" % found)
    run, findings = play(dai, project, goals=["Nobody"])
    check(any("'Nobody' is not in" in f["message"] for f in findings), "a goal that is nowhere: %s" % findings)


def turned_controls(dai, check, project):
    """kit.walk's `facing` turns what "w" means; the bot has to follow it."""
    with open(os.path.join(ROOT, "examples", "night_watch", "scripts", "player.js")) as f:
        source = f.read().replace("jump: 0 }", "jump: 0, facing: 1.5708 }")
    dai.ok("script.write", project=project, path="player.js", source=source)
    run, findings = play(dai, project)
    check(run["outcome"] == "won" and findings == [], "with turned controls too: %s %s" % (run, findings))


EXIT = """
function frame() {
    var at = node.getPos(self), who = node.getPos(scene.find("Player"));
    kit.goal(self, "Out");
    if (Math.hypot(at[0] - who[0], at[2] - who[2]) < 1.5) game.win("out");
}
"""
RETIRING_GUARD = """
var time = 0;
function frame() {
    time += state.dt;
    if (time < 3) kit.enemy(self, { target: scene.find("Player"), sight: 20, fov: 360, speed: 0.1, chaseSpeed: 0.1 });
    else kit.halt(self);
}
"""


def forgets_the_retired(dai, check, project):
    """A guard that gave up its trade in the middle of a chase: the bot hides, then comes out again."""
    dai.ok("project.create", path=project)
    put_box(dai, project, "Floor", [24, 1, 24], [0, -0.5, 0], "static")
    dai.ok("scene.add", project=project, name="Closet", kind="empty", position=[3, 0.5, 4])
    dai.ok("scene.add", project=project, name="Exit", kind="empty", position=[6, 0.5, -8])
    put_box(dai, project, "Guard", [0.6, 1, 0.6], [0, 0.5, -3], "dynamic")
    put_box(dai, project, "Player", [0.6, 1, 0.6], [0, 0.5, 6], "dynamic")
    for name, source in (("Guard", RETIRING_GUARD), ("Closet", "function frame() { kit.hideout(self, { text: 'Hide' }); }"),
                         ("Player", "function frame() { kit.walk(self, { speed: 3 }); kit.use(self); }"),
                         ("Exit", EXIT)):
        dai.ok("script.write", project=project, path=name.lower() + ".js", source=source, attach=name)
    run, findings = play(dai, project)
    said = [m["words"] for m in run.get("milestones", [])]
    check(said == ["Out"], "the run lists each new goal with its words: %s" % said)
    check(run["outcome"] == "won" and findings == [], "a creature that hunts no more is no danger: %s %s" % (run, findings))


BED = """
function init() { kit.hold(self, { exit: [2, 0.5, 6] }); }
function frame() { if (kit.heldBy() && kit.usable(self, { text: "Get up", hold: 1 }) === "used") { kit.letGo(); kit.forget(self); } }
"""


def gets_up(dai, check, project):
    """A game that starts in a bed, which hides nobody: the bot holds the key as long as that takes and goes on."""
    dai.ok("project.create", path=project)
    put_box(dai, project, "Floor", [24, 1, 24], [0, -0.5, 0], "static")
    dai.ok("scene.add", project=project, name="Bed", kind="empty", position=[0, 0.5, 6])
    dai.ok("scene.add", project=project, name="Exit", kind="empty", position=[6, 0.5, -8])
    put_box(dai, project, "Player", [0.6, 1, 0.6], [0, 0.5, 6], "dynamic")
    for name, source in (("Bed", BED), ("Exit", EXIT),
                         ("Player", "function frame() { kit.walk(self, { speed: 3 }); kit.use(self); }")):
        dai.ok("script.write", project=project, path=name.lower() + ".js", source=source, attach=name)
    run, findings = play(dai, project)
    check(run["outcome"] == "won" and findings == [], "the bot gets up from a seat: %s %s" % (run, findings))


def warns_of_files(dai, check, project):
    """What is shared every tick without a prefix is a file written every tick."""
    dai.ok("project.create", path=project)
    put_box(dai, project, "Player", [0.6, 1, 0.6], [0, 0.5, 0], "static")
    dai.ok("script.write", project=project, path="player.js", source='function frame() { kit.share("pose", state.time); kit.share("scene-pose", state.time); }', attach="Player")
    warnings = dai.ok("playtest", project=project, styles=["idle"], ticks=120)["warnings"]
    check(len(warnings) == 1 and "'pose'" in warnings[0], "a key written every tick is warned of: %s" % warnings)


def acts_on_a_ride(dai, check, project):
    """On a floor of its own above the map, a lift say, there is no way to a button, but the bot stands beside it."""
    dai.ok("project.create", path=project)
    put_box(dai, project, "Ground", [8, 1, 8], [30, -20, 0], "static")
    put_box(dai, project, "Cabin", [2, 0.2, 2], [0, 5, 0], "kinematic")
    dai.ok("scene.add", project=project, name="Button", kind="empty", position=[0.8, 6, 0])
    put_box(dai, project, "Player", [0.6, 1, 0.6], [-0.5, 5.65, 0], "dynamic")
    for name, source in (("Button", 'function frame() { kit.goal(self, "Down"); if (kit.usable(self) === "used") game.win("down"); }'),
                         ("Player", "function frame() { kit.walk(self, { speed: 3 }); kit.use(self); }")):
        dai.ok("script.write", project=project, path=name.lower() + ".js", source=source, attach=name)
    run, findings = play(dai, project)
    check(run["outcome"] == "won" and findings == [], "the bot presses a button on a lift: %s %s" % (run, findings))


def put_box(dai, project, name, size, position, motion):
    dai.ok("scene.add", project=project, name=name, size=size, position=position, motion=motion, color=[0.5, 0.4, 0.3])


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def guard(dai):
    return value(dai, "kit.shared('run-guard', null)")


def put(dai, name, x, z):
    value(dai, "node.setPos(scene.find('%s'), %f, 0.6, %f)" % (name, x, z))


def guard_behaves(dai, check, project):
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=120)
    check(guard(dai) == "patrol", "the guard patrols while nobody is near: %s" % guard(dai))
    at = dai.ok("state.query", nodes=["Guard"])["nodes"][0]["pos"]
    put(dai, "Player", at[0], at[2] + 4)
    dai.ok("sim.step", ticks=40)
    check(guard(dai) == "chase", "it sees the visitor and chases: %s" % guard(dai))
    put(dai, "Player", -6, -8)          # into the far corner of the house
    seen = []
    for _ in range(60):
        dai.ok("sim.step", ticks=30)
        if not seen or seen[-1] != guard(dai):
            seen.append(guard(dai))
    check("search" in seen and seen[-1] == "patrol", "loses it, searches, gives up: %s" % seen)


def bot_checks(dai, check, out_dir, dai_bin):
    good, broken = os.path.join(out_dir, "NightWatch"), os.path.join(out_dir, "NightWatchBroken")
    build(dai_bin, good)
    build(dai_bin, broken, "--broken")
    wins(dai, check, good)
    reports_broken(dai, check, broken, out_dir)
    guard_behaves(dai, check, good)
    check(dai.ok("state.errors")["errors"] == [], "no script errors in the example")
    dai.ok("sim.stop")
    turned_controls(dai, check, good)
    forgets_the_retired(dai, check, os.path.join(out_dir, "Retired"))
    gets_up(dai, check, os.path.join(out_dir, "Bed"))
    acts_on_a_ride(dai, check, os.path.join(out_dir, "Ride"))
    warns_of_files(dai, check, os.path.join(out_dir, "Files"))


if __name__ == "__main__":
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    bot_checks(session, test_agent.check, os.path.abspath(sys.argv[1]), test_agent.DAI)
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

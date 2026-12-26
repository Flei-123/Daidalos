"""game.changeScene: two scenes, a spawn point, what travels with the player,
rewind and save across the change, and no leak over many changes."""
import glob
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

HOUSE = "scenes/main.daidalos"
CELLAR = "scenes/cellar.daidalos"

PLAYER = """
function init() { kit.arrive(self); }
function frame() { kit.walk(self, {speed: 3, jump: 0}); kit.use(self, {hint: false}); }
"""


def portal(scene, spawn):
    return ('function frame() {\n'
            '    var p = scene.find("Player"), a = node.getPos(+self), b = node.getPos(+p);\n'
            '    if (Math.abs(a[0] - b[0]) < 0.6 && Math.abs(a[2] - b[2]) < 0.6)\n'
            '        game.changeScene("%s", {spawn: "%s"});\n'
            '}\n' % (scene, spawn))


def build_house(dai, project):
    dai.ok("project.create", path=project)
    dai.ok("scene.create", project=project, scene=CELLAR)
    for scene, names in ((HOUSE, ("Stairs", "Landing", CELLAR, "Entry")),
                         (CELLAR, ("Ladder", "Entry", HOUSE, "Landing"))):
        def add(name, size, position, motion="static"):
            dai.ok("scene.add", project=project, scene=scene, name=name, size=size,
                   position=position, motion=motion, color=[0.5, 0.45, 0.4])
        door, spawn, target, arrive_at = names
        add("Floor", [16, 1, 16], [0, -0.5, 0])
        add("Player", [0.6, 1, 0.6], [0, 0.5, 4], motion="dynamic")
        add(door, [0.4, 0.1, 0.4], [0, 0.05, -4], motion="kinematic")
        dai.ok("scene.add", project=project, scene=scene, name=spawn, kind="empty", position=[3, 0.5, 0])
        script = "%s.js" % door.lower()
        dai.ok("script.write", project=project, scene=scene, path=script,
               source=portal(target, arrive_at), attach=door)
        dai.ok("script.write", project=project, scene=scene, path="player.js", source=PLAYER,
               attach="Player")
    dai.ok("scene.add", project=project, scene=HOUSE, name="Key", size=[0.3, 0.1, 0.15],
           position=[0, 0.05, 2.6], motion="static", color=[1, 0.8, 0.1])
    dai.ok("script.write", project=project, scene=HOUSE, path="key.js", attach="Key",
           source='function frame() { kit.pickup(self, {item: "key"}); }')


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def where(dai, name):
    return dai.ok("state.query", nodes=[name])["nodes"][0]["pos"]


def walk_down_and_back(dai, check):
    dai.ok("sim.step", ticks=10)
    dai.ok("sim.step", ticks=3, hold=["e"])
    check(value(dai, "kit.has('key')") is True, "the key is picked up")
    dai.ok("sim.step", ticks=200, hold=["w"])
    check(value(dai, "game.scene()") == CELLAR, "the stairs lead into the cellar: %s" % value(dai, "game.scene()"))
    check(value(dai, "game.spawn()") == "Entry", "arrived at the spawn point")
    check(value(dai, "kit.has('key')") is True, "the inventory travels along")
    tick = dai.ok("sim.step", ticks=1)["tick"]
    check(tick > 200, "ticks run on across the change: %d" % tick)
    player = where(dai, "Player")
    check(abs(player[0] - 3) < 0.2, "the player stands at Entry: %s" % player)
    value(dai, "node.setPos(scene.find('Player'), 0, 0.5, -4)")
    dai.ok("sim.step", ticks=5)
    check(value(dai, "game.scene()") == HOUSE, "and back up")
    check(value(dai, "+scene.find('Key')") <= 0, "the key taken before is not there again")


def rewind_and_save(dai, check, out_dir):
    now = dai.ok("sim.step", ticks=30, hold=["d"])
    saved = os.path.join(out_dir, "across.json")
    first = dai.ok("state.save", out=saved)
    dai.ok("sim.seek", tick=20)
    check(dai.ok("state.query", nodes=["Key"])["nodes"] == [], "tick 20: the key is in the pocket")
    again = dai.ok("sim.seek", tick=first["tick"])
    check(again["checksum"] == first["checksum"], "rewound and replayed across two changes: %s %s" % (again, first))
    loaded = dai.ok("state.load", file=saved, verify=True)
    check(loaded["tick"] == now["tick"], "a saved run loads across the changes: %s" % loaded)


def bad_scene(dai, check):
    value(dai, "game.changeScene('scenes/nowhere.daidalos')")
    dai.ok("sim.step", ticks=2)
    errors = dai.ok("state.errors")["errors"]
    check(any("nowhere" in e["message"] for e in errors), "a missing scene is reported: %s" % errors)
    check(value(dai, "game.scene()") == HOUSE, "and the run stays where it was")


def memory_of(pid):
    with open("/proc/%d/status" % pid) as status:
        return next(int(line.split()[1]) for line in status if line.startswith("VmRSS:"))


def change(dai, times):
    for i in range(times):
        value(dai, "game.changeScene('%s')" % (CELLAR if i % 2 == 0 else HOUSE))
        dai.ok("sim.step", ticks=2)


def does_not_leak(dai, check, project):
    dai.ok("sim.start", project=project)
    change(dai, 40)                     # caches and allocator pools fill up first
    before = memory_of(dai.p.pid)
    change(dai, 400)
    grown = memory_of(dai.p.pid) - before
    print("  memory after 400 scene changes: %+d kB" % grown)
    check(grown < 20000, "400 changes do not pile up memory: %d kB" % grown)


def one_clock(check):
    """A world's own tick starts over in every scene: only run_tick() reads it."""
    readers = [os.path.basename(path)
               for path in glob.glob(os.path.join(ROOT, "src", "game", "*.cpp")) +
               glob.glob(os.path.join(ROOT, "src", "agent", "**", "*.cpp"), recursive=True)
               if "dai_current_tick" in open(path).read()]
    check(readers == ["game_scene_change.cpp"], "ticks are read through run_tick(): %s" % readers)


def scene_change_checks(dai, check, out_dir):
    one_clock(check)
    project = os.path.join(out_dir, "TwoScenes")
    build_house(dai, project)
    dai.ok("sim.start", project=project)
    walk_down_and_back(dai, check)
    rewind_and_save(dai, check, out_dir)
    check(dai.ok("state.errors")["errors"] == [], "no script errors across scenes")
    bad_scene(dai, check)
    does_not_leak(dai, check, project)
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    scene_change_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

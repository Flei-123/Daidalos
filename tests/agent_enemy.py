"""kit.enemy, kit.sees and kit.noise: an enemy that patrols, looks, listens,
chases, searches and gives up, driven through build/dai."""
import math
import os

GUARD = """
var ROUTE = [[-6, 0, -4], [6, 0, -4]];
function frame() {
    var e = kit.enemy(self, { target: scene.find("Player"), route: ROUTE, sight: 9, fov: 100,
                              searchTime: 3, lookTime: 1 });
    store.set("run-guard", e.state);
    if (e.reached) store.set("run-caught", "yes");
}
"""


def build_yard(dai, project):
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Floor", size=[24, 1, 24], position=[0, -0.5, 0],
           motion="static", color=[0.4, 0.5, 0.4])
    # A wall between the patrol line and the player's corner.
    dai.ok("scene.add", project=project, name="Wall", size=[8, 3, 0.4], position=[-6, 1.5, 2],
           motion="static", color=[0.5, 0.4, 0.3])
    # A closed hut in the far corner: whoever is inside is neither seen nor reached.
    for name, size, position in (("North", [3, 3, 0.3], [9.5, 1.5, 8]), ("South", [3, 3, 0.3], [9.5, 1.5, 11]),
                                 ("West", [0.3, 3, 3], [8, 1.5, 9.5]), ("East", [0.3, 3, 3], [11, 1.5, 9.5])):
        dai.ok("scene.add", project=project, name="Hut%s" % name, size=size, position=position,
               motion="static", color=[0.5, 0.4, 0.3])
    dai.ok("scene.add", project=project, name="Guard", size=[0.6, 1, 0.6], position=[-6, 0.5, -4],
           motion="dynamic", color=[0.2, 0.2, 0.6])
    dai.ok("scene.add", project=project, name="Player", size=[0.6, 1, 0.6], position=[-6, 0.5, 6],
           motion="dynamic", color=[0.9, 0.3, 0.2])
    dai.ok("script.write", project=project, path="guard.js", source=GUARD, attach="Guard")
    dai.ok("script.write", project=project, path="player.js",
           source='function frame() { kit.walk(self, {speed: 3}); }', attach="Player")


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def where(dai, name):
    return dai.ok("state.query", nodes=[name])["nodes"][0]["pos"]


def state_of(dai):
    return value(dai, "store.get('run-guard')")


def move(dai, name, x, z):
    value(dai, "node.setPos(scene.find('%s'), %f, 0.5, %f)" % (name, x, z))


def states_over(dai, ticks, step=15):
    seen = []
    for _ in range(ticks // step):
        dai.ok("sim.step", ticks=step)
        now = state_of(dai)
        if not seen or seen[-1] != now:
            seen.append(now)
    return seen


def patrols_unaware(dai, check):
    dai.ok("sim.step", ticks=30)
    start = where(dai, "Guard")
    dai.ok("sim.step", ticks=120)
    there = where(dai, "Guard")
    check(there[0] - start[0] > 2.5 and abs(there[2] + 4) < 0.5, "the guard walks its route: %s" % there)
    check(state_of(dai) == "patrol", "behind a wall the player is neither seen nor heard: %s" % state_of(dai))
    check(value(dai, "kit.sees(scene.find('Guard'), scene.find('Player'), {range: 30, fov: 360})") is False,
          "a wall hides the player")


def hears_and_looks(dai, check):
    guard = where(dai, "Guard")
    value(dai, "kit.noise([%f, 0, %f], 8, 'thrown')" % (guard[0] - 4, guard[2]))
    seen = states_over(dai, 720)     # there and the long way back
    check(seen[0] == "investigate", "a noise behind it is investigated: %s" % seen)
    check("giveup" in seen and seen[-1] == "patrol", "nothing there: back to the route: %s" % seen)


def sees_chases_and_gives_up(dai, check):
    guard = where(dai, "Guard")
    facing = value(dai, "kit.facing(scene.find('Guard'))")
    ahead = 4 if facing[0] > 0 else -4
    move(dai, "Player", guard[0] + ahead, guard[2])
    dai.ok("sim.step", ticks=30)
    check(state_of(dai) == "chase", "in front of it the player is chased: %s" % state_of(dai))
    dai.ok("sim.step", ticks=90)
    check(value(dai, "store.get('run-caught')") == "yes", "the chase reaches the player")
    move(dai, "Player", 9.5, 9.5)    # into the hut
    seen = states_over(dai, 900)
    check(seen[0] in ("chase", "search") and "search" in seen, "out of sight it searches: %s" % seen)
    check("giveup" in seen and seen[-1] == "patrol", "then it gives up and patrols: %s" % seen)


def steps_are_heard(dai, check):
    dai.ok("sim.start", project=dai.enemy_project)
    dai.ok("sim.step", ticks=30)
    move(dai, "Guard", 0, 6)
    move(dai, "Player", 4, 6)
    value(dai, "kit.turn(scene.find('Guard'), 1.5708, 0)")      # facing away, -X
    dai.ok("sim.step", ticks=20, hold=["s", "c"])
    check(state_of(dai) == "patrol", "sneaking 4 m behind goes unheard: %s" % state_of(dai))
    dai.ok("sim.step", ticks=20, hold=["w", "shift"])
    check(state_of(dai) in ("investigate", "chase"), "running there does not: %s" % state_of(dai))


def rewind_repeats(dai, check):
    dai.ok("sim.step", ticks=100)
    before = (state_of(dai), where(dai, "Guard"))
    dai.ok("sim.seek", tick=40)
    dai.ok("sim.seek", tick=170)
    after = (state_of(dai), where(dai, "Guard"))
    check(before[0] == after[0] and math.dist(before[1], after[1]) < 1e-4,
          "the same after a rewind: %s %s" % (before, after))


def enemy_checks(dai, check, out_dir):
    dai.enemy_project = os.path.join(out_dir, "Yard")
    build_yard(dai, dai.enemy_project)
    dai.ok("sim.start", project=dai.enemy_project)
    check(value(dai, "typeof kit.chase + ' ' + typeof kit.patrol") == "undefined undefined",
          "kit.enemy is the only enemy")
    # As JavaScript, every enemy ran its own cold copy: 20 of them cost several ms a tick.
    check(value(dai, "['sees', 'noise', 'hears', 'goTo', 'halt', 'enemy'].every("
                     "function (part) { return ('' + kit[part]).indexOf('[native code]') > 0; })") is True,
          "creatures are native (src/creature/)")
    patrols_unaware(dai, check)
    hears_and_looks(dai, check)
    sees_chases_and_gives_up(dai, check)
    steps_are_heard(dai, check)
    rewind_repeats(dai, check)
    check(dai.ok("state.errors")["errors"] == [], "no script errors in the senses")
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    enemy_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

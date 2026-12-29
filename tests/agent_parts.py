"""Parts of a world (docs/STREAMING.md): a lift through four floors that load in
the background, the door waiting for them, what was changed staying changed,
the same run again in a replay, and no memory piling up."""
import os

import parts_world as tower
from agent_scene_change import memory_of


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def state_of(dai, k):
    return value(dai, "kit.parts.state('%s')" % tower.part_name(k))


def exists(dai, name):
    return value(dai, "+scene.find('%s')" % name) > 0


def ride(dai, check, floor):
    """Sends the lift to a floor and steps until its door is open there. On the
    way the door must never open while the floor is not there."""
    value(dai, "kit.liftCall(scene.find('%s'), %d)" % (tower.CABIN, floor))
    height = floor * tower.HEIGHT - 0.15
    for _ in range(100):
        dai.ok("sim.step", ticks=6)
        y = value(dai, "node.getPos(scene.find('%s'))[1]" % tower.CABIN)
        if abs(y - height) < 0.05 and state_of(dai, floor) == "ready":
            break
    dai.ok("sim.step", ticks=120)
    check(state_of(dai, floor) == "ready", "floor %d is there on arrival: %s" % (floor + 1, state_of(dai, floor)))
    check(exists(dai, tower.part_name(floor) + "Slab"), "and its nodes are in the world")


def left_floors_are_gone(dai, check, here):
    for k in range(tower.FLOORS):
        if k != here:
            check(state_of(dai, k) == "gone" and not exists(dai, tower.part_name(k) + "Slab"),
                  "floor %d is let go: %s" % (k + 1, state_of(dai, k)))


def lift(dai):
    return value(dai, "kit.shared('scene-lift')")


def door_waits(dai, check):
    dai.ok("sim.step", ticks=5)
    check(state_of(dai, 0) == "loading" and lift(dai)["open"] == 0,
          "the door is shut while its floor loads: %s %s" % (state_of(dai, 0), lift(dai)))
    dai.ok("sim.step", ticks=120)
    check(state_of(dai, 0) == "ready" and lift(dai)["open"] > 0, "and opens when it is there: %s" % lift(dai))


def behaviours_come_and_go(dai, check):
    ticks = "kit.shared('scene-ticks-' + +scene.find('Floor1Lintel'), 0)"
    before = value(dai, ticks)
    dai.ok("sim.step", ticks=10)
    check(value(dai, ticks) == before + 10, "a behaviour in a part runs: %s" % before)
    value(dai, "kit.parts.unload('Floor1')")
    dai.ok("sim.step", ticks=10)
    total = value(dai, "kit.shared('scene-ticks-%d', 0)" % (1 << 20))
    dai.ok("sim.step", ticks=10)
    check(not exists(dai, "Floor1Lintel"), "the floor is gone")
    value(dai, "kit.parts.auto('Floor1')")
    value(dai, "kit.parts.load('Floor1')")
    dai.ok("sim.step", ticks=60)
    check(value(dai, ticks) > before, "its count survives and goes on: %s %s" % (value(dai, ticks), total))


def changes_stay(dai, check):
    crate = "%sCrate" % tower.part_name(1)
    ride(dai, check, 1)
    value(dai, "node.setPos(scene.find('%s'), 4.5, 5.5, -3)" % crate)
    dai.ok("sim.step", ticks=90)
    before = dai.ok("state.query", nodes=[crate])["nodes"][0]["pos"]
    ride(dai, check, 2)
    left_floors_are_gone(dai, check, 2)
    ride(dai, check, 1)
    after = dai.ok("state.query", nodes=[crate])["nodes"][0]["pos"]
    check(max(abs(a - b) for a, b in zip(before, after)) < 0.1,
          "the moved crate is where it was left: %s %s" % (before, after))


def replays_the_same(dai, check, out_dir):
    saved = os.path.join(out_dir, "tower.json")
    first = dai.ok("state.save", out=saved)
    dai.ok("sim.seek", tick=50)
    again = dai.ok("sim.seek", tick=first["tick"])
    check(again["checksum"] == first["checksum"],
          "a replay with background loading agrees: %s %s" % (again, first))
    loaded = dai.ok("state.load", file=saved, verify=True)
    check(loaded["tick"] == first["tick"], "a saved run with parts loads: %s" % loaded)


def does_not_pile_up(dai, check):
    def changes(times):
        for i in range(times):
            value(dai, "kit.parts.load('Floor%d')" % (i % 4 + 1))
            value(dai, "kit.parts.unload('Floor%d')" % ((i + 3) % 4 + 1))
            dai.ok("sim.step", ticks=40)
    changes(12)                     # pools and caches fill first
    before = memory_of(dai.p.pid)
    changes(60)
    grown = memory_of(dai.p.pid) - before
    print("  memory after 60 part changes: %+d kB" % grown)
    check(grown < 20000, "60 part changes do not pile up memory: %d kB" % grown)


def near_parts_come_by_themselves(dai, check, project):
    dai.ok("scene.set", project=project, scene="scenes/main.daidalos", node="Floor1",
           props={"part.reach": 8})
    dai.ok("sim.start", project=project)
    check(exists(dai, "Floor1Slab"), "what is within reach at the start is there on the first tick")


def parts_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "Tower")
    tower.build(dai, project)
    dai.ok("sim.start", project=project)
    check(state_of(dai, 2) == "gone", "nothing loads unasked: %s" % state_of(dai, 2))
    door_waits(dai, check)
    behaviours_come_and_go(dai, check)
    for floor in (1, 2, 3, 0):
        ride(dai, check, floor)
        left_floors_are_gone(dai, check, floor)
    changes_stay(dai, check)
    replays_the_same(dai, check, out_dir)
    does_not_pile_up(dai, check)
    check(dai.ok("state.errors")["errors"] == [], "no script errors with parts")
    near_parts_come_by_themselves(dai, check, project)
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    parts_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

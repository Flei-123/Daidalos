"""Waves, storm and lightning in a running game (docs/SEA.md), through build/dai."""
import os

from agent_rays import box, value

MINUTE = 3600           # ticks


def build_sea(dai, project):
    """A pile and a roof in a sea with a storm that begins calm."""
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Sea", kind="water", position=[0, 0, 0], size=[4000, 0, 4000],
           props={"water.seaHeight": 9, "water.seaLength": 170})
    dai.ok("scene.add", project=project, name="Weather", kind="storm", props={"storm.strength": 0})
    box(dai, project, "Pile", [2, 30, 2], [0, -4, 0])
    box(dai, project, "Roof", [6, 0.3, 6], [40, 14, 0])
    dai.ok("scene.add", project=project, name="Buoy", kind="sphere", size=[1, 1, 1], position=[15, 20, 15], motion="dynamic")
    dai.ok("scene.add", project=project, name="Camera", kind="camera", position=[30, 12, 30], look_at=[0, 0, 0])


def wave_height(dai):
    """Four times the scatter of the surface over a wide field: what sailors call the height of the waves."""
    return value(dai, "var n = 0, sum = 0, sq = 0; for (var x = -900; x <= 900; x += 60) for (var z = -900; z <= 900; z += 60) {"
                      "var y = water.height(x, z); n++; sum += y; sq += y * y; } 4 * Math.sqrt(sq / n - sum * sum / n / n)")


def calm_and_storm(dai, check):
    calm = wave_height(dai)
    check(0.1 < calm < 0.8, "a calm sea still moves: %.2f m" % calm)
    check(value(dai, "storm.strength()") == 0, "the strength of the node is the strength of the storm")
    check(value(dai, "water.height(5000, 0)") is None, "there is no water beside the water")
    check(value(dai, "storm.blend(1, 3)") is True, "a script lets the storm rise")
    dai.ok("sim.step", ticks=90)
    half = value(dai, "storm.strength()")
    check(0.4 < half < 0.6, "half the time later it is half way: %.2f" % half)
    dai.ok("sim.step", ticks=100)
    check(value(dai, "storm.strength()") == 1, "then it has arrived")
    high = wave_height(dai)
    check(7 < high < 11, "a hurricane raises the waves the node asks for: %.1f m of 9" % high)


def wind(dai, check):
    open_air, sheltered = value(dai, "[storm.wind([40, 16, 0]), storm.wind([40, 12, 0])].map(function (w) {"
                                     "return Math.hypot(w[0], w[2]); })")
    check(open_air > 15 and sheltered < 0.2 * open_air, "a roof keeps the wind off: %.1f and %.1f m/s" % (open_air, sheltered))


def rising_water(dai, check):
    before = value(dai, "var w = water.at(300, 300); [w.y, w.rise]")
    dai.ok("sim.step", ticks=1)
    after = value(dai, "var w = water.at(300, 300); [w.y, w.rise]")
    # the water also goes sideways, so the height at a place changes a little differently
    check(abs((after[0] - before[0]) * 60 - before[1]) < 2.5, "rise is how fast the water comes up: %s then %s" % (before, after))


def heard(dai, name):
    return [e["tick"] for e in dai.ok("state.events", limit=1000, kind="audio")["events"] if e["a"].startswith(name)]


def thunder(dai, check):
    now = dai.ok("state.query")["tick"]
    known = len(heard(dai, "thunder"))
    check(value(dai, "storm.strike(1000, 0)") is True, "a script calls a strike")
    dai.ok("sim.step", ticks=150)
    check(len(heard(dai, "thunder")) == known, "a kilometre away nothing is heard for 2.5 seconds")
    dai.ok("sim.step", ticks=60)
    ticks = heard(dai, "thunder")
    check(len(ticks) > known and 165 < ticks[-1] - now < 185, "then the thunder arrives: %s after tick %d" % (ticks, now))


def told_to_strike(dai, check):
    """What a film's track does: the place in the node changes, once or gliding."""
    known = len(heard(dai, "thunder"))
    for x in (100, 200, 343, 343):
        value(dai, "node.setVec(scene.find('Weather'), 'storm.strike', %d, 0, 0)" % x)
        dai.ok("sim.step", ticks=1)
    dai.ok("sim.step", ticks=90)
    count = len(heard(dai, "thunder")) - known
    check(count == 1, "a place that glides somewhere is struck once, on arrival: %d" % count)


def minute_of_hurricane(dai, project):
    dai.ok("sim.start", project=project)
    value(dai, "storm.blend(1, 0)")
    dai.ok("sim.step", ticks=MINUTE)
    return dai.ok("state.query")["checksum"], value(dai, "water.at(12, -7)")


def sea_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "StormSea")
    build_sea(dai, project)
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=2)
    for part in (calm_and_storm, wind, rising_water, thunder, told_to_strike):
        part(dai, check)
    check(len(heard(dai, "splash")) > 0, "waves are heard where they hit the pile")
    check(dai.ok("state.errors")["errors"] == [], "no script errors around the sea")
    dai.ok("sim.stop")
    first = minute_of_hurricane(dai, project)
    dai.ok("sim.stop")
    check(first == minute_of_hurricane(dai, project), "a minute of hurricane comes out the same twice: %s" % (first,))
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    sea_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

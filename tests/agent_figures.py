"""Figures on special ways (docs/FIGURES.md): an upright and a crawling walker go
round a course for ten simulated minutes; then the fight, swim, gun and director
blocks of the kit. Driven through build/dai."""
import json
import math
import os
import sys

from figure_blocks import dead_lift, director, gun, melee, moving_floor, swim
from figure_course import WALKERS, build_course

TEN_MINUTES = 36000
LONGEST_LEG = 60        # s between two arrivals; more is a hang
FOOT_LIMIT = 0.02       # m between a planted foot and the step under it
MISSED_LIMIT = 0.1      # share of planted feet the drawn joint misses by 5 cm


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def report(dai, name):
    return json.loads(value(dai, "store.get('run-%s')" % name))


def places(dai):
    return [node["pos"] for node in dai.ok("state.query", nodes=list(WALKERS))["nodes"]]


def course(dai, check, out_dir):
    project = os.path.join(out_dir, "FigureCourse")
    build_course(dai, project)
    dai.ok("sim.start", project=project)
    ticks = int(os.environ.get("DAI_FIGURE_TICKS", TEN_MINUTES))
    dai.ok("sim.step", ticks=ticks)
    for name, plan in WALKERS.items():
        seen = report(dai, name)
        print("  %-8s %s" % (name, seen))
        check(seen["longest"] < LONGEST_LEG, "%s never hangs: %s" % (name, seen))
        check(seen["arrived"] >= len(plan["goals"]), "%s went round its course: %s" % (name, seen))
        check(len(seen["ways"]) >= 3, "%s used three kinds of way: %s" % (name, seen))
        check(seen["above"] < FOOT_LIMIT, "%s's planted feet touch the ground: %s" % (name, seen))
        # A turn on the spot leaves a limb behind for a step or two.
        check(seen["missed"] < MISSED_LIMIT, "%s's drawn feet reach their places: %s" % (name, seen))
        check(seen["slid"] < 1e-3, "%s's planted feet do not slide: %s" % (name, seen))
    first = places(dai)
    dai.ok("sim.seek", tick=ticks // 2)
    dai.ok("sim.seek", tick=ticks)
    again = places(dai)
    check(all(math.dist(a, b) < 1e-4 for a, b in zip(first, again)), "a replay repeats: %s %s" % (first, again))
    check(dai.ok("state.errors")["errors"] == [], "no script errors on the course")


PARTS = (course, melee, gun, swim, director, moving_floor, dead_lift)


def figure_checks(dai, check, out_dir, only=()):
    for part in PARTS:
        if not only or part.__name__ in only:
            part(dai, check, out_dir)


if __name__ == "__main__":
    import tempfile

    import test_agent

    agent = test_agent.Dai()
    with tempfile.TemporaryDirectory() as folder:
        figure_checks(agent, test_agent.check, folder, os.environ.get("DAI_FIGURE_PARTS", "").split())
        agent.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

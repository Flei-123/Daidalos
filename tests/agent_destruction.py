"""Destruction in the running game (kit.breakable, kit.wildfire, kit.crater): a tower stays up
until it is hit, then comes down, leaves a crater and sets the meadow alight, the same on every
run. Driven through build/dai, part of tests/test_agent.py.
"""
import json
import os
import subprocess
import sys

BUILD = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples", "cooling_tower")
PIECES = 648
AFTER_THE_HIT = "JSON.stringify([kit.breakable.stats(), kit.wildfire.stats()])"


def value(dai, code):
    return json.loads(dai.ok("script.eval", code=code)["value"])


def ground_at(dai):
    return value(dai, "JSON.stringify(physics.raycast([-60, 30, -60], [0, -1, 0], 60).point[1])")


def crater_checks(dai, check, project):
    dai.ok("sim.start", project=project, scene="scenes/tower.daidalos")
    dai.ok("sim.step", ticks=2)
    before = ground_at(dai)
    value(dai, "JSON.stringify(kit.crater(-60, -60, 8, 3))")
    dai.ok("sim.step", ticks=2)
    after = ground_at(dai)
    dai.ok("sim.stop")
    check(abs(before - after - 3) < 0.2, "the crater is 3 m deep for the physics: %s to %s" % (before, after))


def run(dai, project):
    dai.ok("sim.start", project=project, scene="scenes/tower.daidalos")
    dai.ok("sim.step", ticks=100)
    whole = value(dai, AFTER_THE_HIT)[0]
    dai.ok("sim.step", ticks=600)
    result = value(dai, AFTER_THE_HIT)
    dai.ok("sim.stop")
    return whole, result


def destruction_checks(dai, check):
    subprocess.run([sys.executable, os.path.join(BUILD, "build.py")], check=True, stdout=subprocess.DEVNULL)
    project = os.path.join(BUILD, "project")
    crater_checks(dai, check, project)
    whole, (tower, fire) = run(dai, project)
    check(whole["standing"] == PIECES and whole["fallen"] == 0, "the tower stands before the hit: %s" % whole)
    check(tower["standing"] < PIECES / 4, "the hit brings it down: %s" % tower)
    check(tower["fallen"] > PIECES / 4, "in chunks, not only as dust: %s" % tower)
    check(tower["rubble"] > 500 and tower["dust"] > 30, "it breaks into rubble under clouds of dust: %s" % tower)
    check(whole["rubble"] == 0 and whole["dust"] == 0, "none of that before the hit: %s" % whole)
    check(fire["burning"] + fire["burnt"] > 60, "the fire spreads: %s" % fire)
    check(run(dai, project)[1] == [tower, fire], "and the same happens on a second run")
    check(tower["highest"] < 5, "nothing is left hanging or flying: %s" % tower)

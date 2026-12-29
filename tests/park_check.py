"""examples/whistle_peak: the playtest bot plays the whole chapter, and says so when a
key thing is missing. On its own, because a chapter takes minutes, not seconds.

    python3 tests/park_check.py [build/dai]"""
import glob
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import test_agent
from test_agent import DAI, ROOT, check

BUILD = os.path.join(ROOT, "examples", "whistle_peak", "build_film.py")
LONGEST = 36000                         # ticks; the bot needs about seven and a half minutes of play
SEEDS = (1, 2, 3)
AT_ONCE = 4                             # engines playing side by side
DECISIONS = {"Microphone": "the park opens", "Parade": "the park sleeps"}     # who gets the whistle: what follows
TONGUES = 0.05                          # metres a snow_drift's tongues are high; sunk deeper, the ruled edge of the way shows
KEY_THINGS = {"scenes/park.daidalos": ["BoothKey", "LeverHandle", "Whistle", "Poster", "StreetTuneEnd", "OrganSwitch", "OrganTuneEnd"],
              "scenes/theatre.daidalos": ["DrawerKey", "Fuse", "WeightWest", "WeightEast"],
              "scenes/lake.daidalos": ["SparkPlug", "FuelCan", "Points"],
              "scenes/station.daidalos": ["ServiceTuneEnd", "DeskKey"]}


def build(out):
    subprocess.run([sys.executable, BUILD, out, "--silent"], env=dict(os.environ, DAI_BIN=DAI), check=True,
                   stdout=subprocess.DEVNULL)
    # A budget makes the bot draw as it goes, which a software renderer needs hours for.
    for budget in glob.glob(os.path.join(out, "scenes", "*.budget.json")):
        os.remove(budget)


def snow_breaks_the_edges(project):
    """Every snow_drift lies high enough for its tongues to reach over the way."""
    for scene in ("park", "lake"):
        with open(os.path.join(project, "scenes", scene + ".daidalos")) as f:
            nodes = re.findall(r"^node \d+\n(.*?)^end$", f.read(), re.M | re.S)
        heights = [float(re.search(r"^  pos \S+ (\S+)", node, re.M)[1]) for node in nodes if "asset models/snow_drift.glb" in node]
        check(heights and min(heights) > -TONGUES, "%s: snow_drift at %s" % (scene, min(heights, default=None)))


def far_carousel_has_its_horses(project):
    """Seen from the coaster the carousel is the same one as on the square, not a bare ring."""
    horses = []
    for scene in ("park", "lake"):
        with open(os.path.join(project, "scenes", scene + ".daidalos")) as f:
            horses.append(f.read().count("asset models/carousel_horse_"))
    check(horses[0] == horses[1] > 0, "horses on the square and seen from the coaster: %s" % horses)


def rides_turn(dai, project):
    """The wheel goes round and its gondolas keep hanging; the lake sees the same rides."""
    cars = []
    for scene in ("park", "lake"):
        with open(os.path.join(project, "scenes", scene + ".daidalos")) as f:
            cars.append(f.read().count("asset models/gondola.glb"))
    check(cars[0] == cars[1] > 0, "gondolas in the park and seen from the lake: %s" % cars)
    scene = "scenes/park.daidalos"
    with open(os.path.join(project, scene)) as f:
        whole = f.read()
    dai.ok("scene.set", project=project, scene=scene, node="Wheel", script="ride.js{axis=z,speed=1,flag=,hung=Gondola}")

    def gondola():
        return dai.ok("state.query", project=project, nodes=["Gondola0"], detail=True)["nodes"][0]

    dai.ok("sim.start", project=project, scene=scene)
    dai.ok("sim.step", project=project, scene=scene, ticks=1)
    before = gondola()
    dai.ok("sim.step", project=project, scene=scene, ticks=120)
    after = gondola()
    dai.ok("sim.stop")
    moved = math.dist(before["pos"], after["pos"])
    check(moved > 3, "the wheel stands still: gondola moved %.2f m" % moved)
    same = abs(sum(a * b for a, b in zip(before["quat"], after["quat"])))
    check(same > 0.999, "the gondola tips over: %s %s" % (before, after))
    with open(os.path.join(project, scene), "w") as f:
        f.write(whole)


class Attempt:
    """One time through the chapter, in a copy of the game of its own, so that several run side by side."""

    def __init__(self, change, verdict, **args):
        self.change, self.verdict, self.args = change, verdict, args

    def play(self, original):
        with tempfile.TemporaryDirectory() as folder:
            project = os.path.join(folder, "Park")
            shutil.copytree(original, project)
            dai = test_agent.Dai()
            self.change(dai, project)
            found = dai.ok("playtest", project=project, styles=["goal"], ticks=LONGEST, **self.args)
            dai.close()
        return found["runs"][0], found["findings"]


def reaches(decision):
    """The end that follows from who gets the whistle, without anything the bot has to say about the way there."""
    def verdict(run, findings):
        check(run["outcome"] == "won" and run["reason"] == DECISIONS[decision] and findings == [], "%s: %s %s" % (decision, run, findings))
    return verdict


def decides_otherwise(dai, project):
    dai.ok("scene.set", project=project, scene="scenes/station.daidalos", node="Chapter", script="chapter.js{decision=Parade}")


def without(scene, name):
    """Without this thing nobody gets to the end."""
    def change(dai, project):
        dai.ok("scene.remove", project=project, scene=scene, node=name)

    def verdict(run, findings):
        kinds = [finding["kind"] for finding in findings]
        check(run["outcome"] != "won" and "unreachable" in kinds, "without %s: %s %s" % (name, run, findings))
    return Attempt(change, verdict)


def plays(project):
    attempts = [Attempt(lambda dai, project: None, reaches("Microphone"), seed=seed) for seed in SEEDS]
    attempts += [without(scene, name) for scene, names in KEY_THINGS.items() for name in names]
    attempts.append(Attempt(decides_otherwise, reaches("Parade")))
    with ThreadPoolExecutor(AT_ONCE) as pool:
        for attempt, result in zip(attempts, pool.map(lambda attempt: attempt.play(project), attempts)):
            attempt.verdict(*result)


def lake_keeps_off_the_path():
    """The ragged bank only grows into the water: the shore path stays dry, the jetty stands in it."""
    sys.path += [os.path.join(ROOT, "examples", "whistle_peak"), os.path.join(ROOT, "tools")]
    import numpy as np
    import surroundings

    def out_at(x, z):
        return surroundings.lake(np.array(x, float), np.array(z, float), np.random.default_rng(surroundings.SEED))

    path = np.linspace(20, 138, 200)
    check(out_at(path, np.full_like(path, -73.0)).max() < 0, "the lake reaches the shore path")
    reach = np.linspace(-108, -80, 40)
    check(out_at(np.full_like(reach, surroundings.JETTY_X), reach).min() > 0, "land under the jetty")


def film_holds_together(dai, project):
    """The film file parses, and its crash still happens: the train takes the arch over the road down."""
    info = dai.ok("film.info", project=project, film="whistle_peak.film")
    check(info.get("seconds") == 40 and len(info.get("shots", [])) == 12, "whistle_peak.film: %s" % info)
    with open(os.path.join(project, "whistle_peak.film")) as f:
        text = f.read()
    check("\nsound " not in text[text.index("\nshot "):], "a sound inside a shot counts from that shot, not from the film")
    scene = "scenes/film_crash.daidalos"
    dai.ok("sim.start", project=project, scene=scene)
    dai.ok("sim.step", project=project, scene=scene, ticks=240)
    beam = dai.ok("state.query", project=project, nodes=["ArchBeam"]).get("nodes", [{}])[0]
    check(beam.get("pos", [0, 9, 0])[1] < 3.5, "the arch over the road still stands: %s" % beam)
    dai.ok("sim.stop")


def main():
    with tempfile.TemporaryDirectory() as folder:
        project = os.path.join(folder, "Park")
        build(project)
        lake_keeps_off_the_path()
        snow_breaks_the_edges(project)
        far_carousel_has_its_horses(project)
        dai = test_agent.Dai()
        film_holds_together(dai, project)
        rides_turn(dai, project)
        dai.close()
        plays(project)
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    return 1 if test_agent.failed else 0


if __name__ == "__main__":
    sys.exit(main())

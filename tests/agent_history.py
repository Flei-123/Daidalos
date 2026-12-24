"""Rewind, state files, in-game saves and game feel, driven through build/dai."""
import json
import os

# Random jitter on purpose: a rewind that loses the seed or an input shows.
HERO_JS = """var coins = 0;
function frame() {
    var v = self.velocity;
    var x = (input.key("d") ? 3 : 0) - (input.key("a") ? 3 : 0);
    self.velocity = [x + (Math.random() - 0.5), v[1], 0];
    coins += 1;
    game.progress(coins / 600);
    if (game.tick() === 20) { game.freeze(5); game.shake(0.3, 10); game.burst("hit", 0, 1, 0); }
    if (game.tick() === 40) { game.save("checkpoint"); }
    if (input.key("space")) { game.load("checkpoint"); }
    if (self.position.x > 4) { game.win("reached the far side"); }
}
"""


def build_game(dai, project):
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Floor", size=[40, 1, 8], position=[0, -0.5, 0],
           motion="static")
    dai.ok("scene.add", project=project, name="Hero", size=[1, 1, 1], position=[0, 0.5, 0],
           motion="dynamic")
    dai.ok("script.write", project=project, path="hero.js", source=HERO_JS, attach="Hero")


def now(dai):
    return dai.ok("sim.step", ticks=0)


def rewind(dai, check, project):
    dai.ok("sim.start", project=project, seed=3)
    dai.ok("sim.step", ticks=30)
    early = dai.ok("sim.seek", tick=30)
    dai.ok("sim.step", ticks=60, hold=["d"])
    late = dai.ok("sim.seek", tick=now(dai)["tick"])

    back = dai.ok("sim.seek", tick=30)
    check(back["tick"] == 30 and back["checksum"] == early["checksum"], "seek back: %s" % back)
    check(back["pending_inputs"] > 0, "the recorded future is kept: %s" % back)
    again = dai.ok("sim.seek", tick=late["tick"])
    check(again["checksum"] == late["checksum"], "playing on reproduces the run: %s" % again)

    dai.ok("sim.seek", tick=50)
    dai.ok("sim.step", ticks=1, hold=["a"])
    check(dai.ok("sim.seek", tick=51)["pending_inputs"] == 0, "a new input replaces the future")


def state_files(dai, check, project, out_dir):
    path = os.path.join(out_dir, "run.state.json")
    dai.ok("sim.start", project=project, seed=5)
    dai.ok("sim.step", ticks=70, hold=["d"])
    saved = dai.ok("state.save", out=path)
    dai.ok("sim.step", ticks=30, hold=["a"])
    straight = dai.ok("sim.seek", tick=now(dai)["tick"])
    dai.ok("sim.stop")

    loaded = dai.ok("state.load", file=path, project=project, verify=True)
    check(loaded["match"] and loaded["checksum"] == saved["checksum"], "state.load: %s" % loaded)
    dai.ok("sim.step", ticks=30, hold=["a"])
    resumed = dai.ok("sim.seek", tick=now(dai)["tick"])
    check(resumed["checksum"] == straight["checksum"], "load and play on equals playing through")

    # A fix in the game code: the same inputs still load, but the state differs.
    dai.ok("script.write", project=project, path="hero.js", source=HERO_JS.replace("3 :", "2 :"))
    changed = dai.ok("state.load", file=path, project=project)
    check(not changed["match"] and changed["tick"] == saved["tick"], "changed game: %s" % changed)
    dai.error("E_REPLAY_MISMATCH", "state.load", file=path, project=project, verify=True)
    dai.error("E_IO", "state.load", file=path + ".missing", project=project)
    dai.ok("script.write", project=project, path="hero.js", source=HERO_JS)


def in_game_saves(dai, check, project):
    dai.ok("sim.start", project=project, seed=2)
    dai.ok("sim.step", ticks=80, hold=["d"])
    check(dai.ok("script.eval", code="game.hasSave('checkpoint')")["value"] is True, "game.save wrote")
    before = now(dai)["tick"]
    dai.ok("sim.step", ticks=1, hold=["space"])
    after = now(dai)["tick"]
    check(after < before, "game.load goes back to the checkpoint: %d -> %d" % (before, after))
    dai.ok("sim.step", ticks=200, hold=["d"])
    goal = now(dai)["goal"]
    check(goal["outcome"] == "won" and 0 < goal["progress"] <= 1, "game reports the win: %s" % goal)
    check(dai.ok("state.events", kind="win")["events"], "the win is an event")


def feel(dai, check, project):
    ticks = {}
    for switch in ("on", "off"):
        dai.ok("sim.start", project=project, seed=9, feel=switch)
        dai.ok("sim.step", ticks=60)
        ticks[switch] = now(dai)["tick"]
    check(ticks == {"on": 55, "off": 60}, "a hit stop holds the tick counter: %s" % ticks)
    check(dai.ok("state.errors")["errors"] == [], "no script errors")


def history_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "Rewind")
    build_game(dai, project)
    rewind(dai, check, project)
    state_files(dai, check, project, out_dir)
    in_game_saves(dai, check, project)
    feel(dai, check, project)
    dai.ok("sim.stop")

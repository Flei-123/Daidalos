"""A gamepad in a running game, fed through build/dai: sticks walk, its buttons
act as the keys they stand for, and a rewind repeats it. No real device."""
import math
import os

PLAYER = """
function frame() {
    kit.walk(self, {speed: 4});
    kit.use(self, {hint: false});
    var p = input.pad();
    store.set("run-pad", JSON.stringify({pad: p, mouse: input.mouseDX(), jump: input.key("space")}));
}
"""


def build_room(dai, project):
    dai.ok("project.create", path=project)

    def add(name, size, position, motion="static"):
        dai.ok("scene.add", project=project, name=name, size=size, position=position,
               motion=motion, color=[0.5, 0.45, 0.4])

    add("Floor", [30, 1, 30], [0, -0.5, 0])
    add("Player", [0.6, 1, 0.6], [0, 0.5, 4], "dynamic")
    add("Coin", [0.3, 0.1, 0.3], [0, 0.05, 1.0])
    dai.ok("script.write", project=project, path="player.js", source=PLAYER, attach="Player")
    dai.ok("script.write", project=project, path="coin.js", attach="Coin",
           source='function frame() { kit.pickup(self, {item: "coin"}); }')


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def read(dai):
    return value(dai, "kit.shared('run-pad')")


def where(dai):
    return dai.ok("state.query", nodes=["Player"])["nodes"][0]["pos"]


def sticks_walk(dai, check):
    dai.ok("sim.step", ticks=10)
    dai.ok("sim.step", ticks=30, pad=[0.1, -0.1, 0, 0, 0, 0])
    check(abs(where(dai)[2] - 4) < 0.01, "inside the dead zone nothing moves: %s" % where(dai))
    start = where(dai)
    dai.ok("sim.step", ticks=30, pad=[0, -1, 0, 0, 0, 0])
    full = start[2] - where(dai)[2]
    check(abs(full - 2) < 0.2, "stick up walks forward at full speed: %.2f m" % full)
    start = where(dai)
    dai.ok("sim.step", ticks=30, pad=[0.59, 0, 0, 0, 0, 0])
    half = where(dai)[0] - start[0]
    check(abs(half - 1) < 0.15, "half a tilt is half the speed: %.2f m" % half)
    dai.ok("sim.step", ticks=30, pad=[0, 0, 0.6, 0, 0, 0])
    dai.ok("sim.step", ticks=1)
    check(read(dai)["pad"]["connected"] is False, "let go at the end of a call")


def buttons_are_keys(dai, check):
    value(dai, "node.setPos(scene.find('Player'), 0, 0.5, 2.3)")
    value(dai, "kit.turn(scene.find('Player'), 0, 0)")
    dai.ok("sim.step", ticks=5)
    dai.ok("sim.step", ticks=3, hold=["pad-x"])
    check(value(dai, "kit.has('coin')") is True, "pad-x is the use key")
    dai.ok("sim.step", ticks=8, hold=["pad-a"])
    check(where(dai)[1] > 0.8, "pad-a jumps like space: %s" % where(dai))


def right_stick_looks(dai, check):
    dai.ok("sim.step", ticks=1, input=[{"tick": 0, "key": "pad-rt", "down": True}],
           pad=[0, 0, 1, 0, 0, 1])
    seen = read(dai)
    check(seen["mouse"] > 8, "the right stick looks around like the mouse: %s" % seen)
    check(seen["pad"]["connected"] and seen["pad"]["rt"] == 1, "input.pad() reads it: %s" % seen)


def timeline_replays_it(dai, check, project):
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=10)
    dai.ok("sim.step", ticks=25, pad=[0.3, -0.9, 0, 0, 0, 0])
    dai.ok("sim.step", ticks=20, hold=["pad-left"])
    end = dai.ok("sim.step", ticks=5)["tick"]
    before = where(dai)
    dai.ok("sim.seek", tick=12)
    dai.ok("sim.seek", tick=end)
    check(math.dist(before, where(dai)) < 1e-5, "sticks and buttons replay exactly: %s %s" % (before, where(dai)))


def gamepad_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "PadRoom")
    build_room(dai, project)
    dai.ok("sim.start", project=project)
    sticks_walk(dai, check)
    right_stick_looks(dai, check)
    buttons_are_keys(dai, check)
    timeline_replays_it(dai, check, project)
    check(dai.ok("state.errors")["errors"] == [], "no script errors with a gamepad")
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    gamepad_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

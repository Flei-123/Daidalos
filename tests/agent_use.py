"""kit.use and the ready made things: a key to pick up, a locked door and a
lever to hold, driven through build/dai."""
import os

PLAYER = """
function frame() {
    kit.walk(self, {speed: 3, jump: 0});
    var look = kit.use(self);
    store.set("run-look", JSON.stringify(look));
}
"""

SCRIPTS = {
    "player.js": ("Player", PLAYER),
    "key.js": ("Key", 'function frame() { kit.pickup(self, {item: "red key"}); }'),
    "door.js": ("Door", 'function frame() { kit.door(self, {needs: "red key", slide: [2.2, 0, 0]}); }'),
    "lever.js": ("Lever", 'function frame() { kit.lever(self, {flag: "power", hold: 1, text: "Power"}); }'),
}


def build_hall(dai, project):
    dai.ok("project.create", path=project)

    def add(name, size, position, motion="static", color=(0.5, 0.45, 0.4)):
        dai.ok("scene.add", project=project, name=name, size=size, position=position,
               motion=motion, color=list(color))

    add("Floor", [16, 1, 20], [0, -0.5, 0], color=(0.4, 0.5, 0.4))
    add("WallLeft", [7, 3, 0.4], [-4.5, 1.5, -3])
    add("WallRight", [7, 3, 0.4], [4.5, 1.5, -3])
    add("Door", [2, 3, 0.3], [0, 1.5, -3], motion="kinematic", color=(0.6, 0.2, 0.2))
    add("Player", [0.6, 1, 0.6], [0, 0.5, 2], motion="dynamic", color=(0.9, 0.3, 0.2))
    add("Key", [0.3, 0.1, 0.15], [3, 0.05, 1], color=(1, 0.8, 0.1))
    add("Lever", [0.3, 0.6, 0.3], [-3, 0.9, 1], color=(0.2, 0.8, 0.2))
    for path, (node, source) in SCRIPTS.items():
        dai.ok("script.write", project=project, path=path, source=source, attach=node)


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def look(dai):
    return value(dai, "kit.shared('run-look')")


def where(dai, name):
    return dai.ok("state.query", nodes=[name])["nodes"][0]["pos"]


def stand(dai, x, z, yaw):
    """Puts the player somewhere, looking along yaw (0 is -Z)."""
    value(dai, "node.setPos(scene.find('Player'), %f, 0.5, %f)" % (x, z))
    value(dai, "kit.turn(scene.find('Player'), %f, 0)" % yaw)
    dai.ok("sim.step", ticks=5)


def press(dai, ticks=3):
    dai.ok("sim.step", ticks=ticks, hold=["e"])
    dai.ok("sim.step", ticks=3)


def locked_door(dai, check):
    stand(dai, 0, -1.4, 0)
    seen = look(dai)
    check(seen["target"] == value(dai, "+scene.find('Door')") and seen["locked"],
          "the eye finds the locked door: %s" % seen)
    press(dai, 60)
    check(abs(where(dai, "Door")[0]) < 0.01, "without the key it stays shut")


def takes_the_key(dai, check):
    stand(dai, 3, 2.3, 0)
    check(look(dai)["text"] == "Take red key", "a key on the floor can be looked at: %s" % look(dai))
    press(dai)
    check(value(dai, "kit.has('red key')") is True, "it goes into the inventory")
    check(value(dai, "+scene.find('Key')") <= 0, "and leaves the scene")
    dai.ok("sim.step", ticks=10)
    check(look(dai)["target"] is None, "nothing left to look at: %s" % look(dai))


def opens_the_door(dai, check):
    stand(dai, 0, -1.4, 0)
    check(look(dai)["locked"] is False and look(dai)["text"] == "Open door", "unlocked now: %s" % look(dai))
    press(dai)
    dai.ok("sim.step", ticks=60)
    check(abs(where(dai, "Door")[0] - 2.2) < 0.05, "the door slides aside: %s" % where(dai, "Door"))
    dai.ok("sim.step", ticks=120, hold=["w"])
    check(where(dai, "Player")[2] < -4, "and the way through is free: %s" % where(dai, "Player"))


def holds_the_lever(dai, check):
    stand(dai, -3, 2.4, 0)
    press(dai, 30)
    check(value(dai, "kit.flag('power')") is False, "half a second is not enough")
    dai.ok("sim.step", ticks=75, hold=["e"])
    check(value(dai, "kit.flag('power')") is True, "held for a second it switches")
    dai.ok("sim.step", ticks=120, hold=["e"])
    check(value(dai, "kit.flag('power')") is True, "keeping the key down does not switch back")


def rewind_repeats(dai, check, project):
    """No script.eval between the seeks: it is an input itself and would cut off
    the recorded keys."""
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=10)
    dai.ok("sim.step", ticks=20, hold=["w"])
    dai.ok("sim.step", ticks=40, hold=["d"])
    press(dai)
    now = dai.ok("sim.step", ticks=1)["tick"]
    before = (value(dai, "kit.items()"), where(dai, "Player"))
    check(before[0] == ["red key"], "walking up to the key and pressing takes it: %s %s" % before)
    dai.ok("sim.seek", tick=20)
    check(dai.ok("state.query", nodes=["Key"])["nodes"], "before the pickup the key lies there again")
    dai.ok("sim.seek", tick=now)
    after = (value(dai, "kit.items()"), where(dai, "Player"))
    check(before == after, "the same after a rewind: %s %s" % (before, after))


def use_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "KeyHall")
    build_hall(dai, project)
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=10)
    locked_door(dai, check)
    takes_the_key(dai, check)
    opens_the_door(dai, check)
    holds_the_lever(dai, check)
    rewind_repeats(dai, check, project)
    check(dai.ok("state.errors")["errors"] == [], "no script errors in the use kit")
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    use_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

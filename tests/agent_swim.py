"""Swimming, diving and breath (kit.swim), a pump on the power grid and a leak with its jet
(docs/DIVING.md), through build/dai.

    tests/agent_swim.py [dai]
"""
import os

from agent_diving import add, value

PLAYER = """
function frame() {
    kit.firstPerson(self, { camera: scene.find("Eyes"), dive: {
        air: 6, lowAir: 3,
        breath: function (what) {
            store.set("run-said", (store.get("run-said") || "") + what + " ");
        } } });
}
"""
LEAK = """
function frame() { kit.leak(self, { pane: scene.find("Pane") }); }
"""


def build(dai, project):
    dai.ok("project.create", path=project)
    add(dai, project, "Sea", (60, 0, 60), kind="water")
    add(dai, project, "Bed", (60, 1, 60), (0, -12, 0))
    add(dai, project, "Player", (0.5, 0.9, 0.5), (0, -0.5, 0), motion="dynamic")
    add(dai, project, "Eyes", position=(0, 0.5, 0), kind="camera", tag="MainCamera")
    # two dry-walled tanks far from the sea, joined by nothing but the leak and the pump
    add(dai, project, "Tank", position=(100, 2, 0), kind="empty", props={"room.size": [4, 4, 4], "room.water": 3})
    add(dai, project, "Sump", position=(105, 2, 0), kind="empty", props={"room.size": [4, 4, 4]})
    add(dai, project, "Crack", (0.1, 0, 0.1), (102.5, 0.8, 0), kind="jet", rotation=[0, 0, -90],
        props={"opening.a": "Tank", "opening.b": "Sump", "opening.size": [0.1, 0.4, 0], "opening.open": 1,
               "emitter.enabled": 0})
    add(dai, project, "Pane", (0.05, 1, 1), (102, 1, 0))
    add(dai, project, "Generator", position=(110, 0, 0), kind="empty", props={"power.supply": 1000})
    add(dai, project, "Pump", position=(106, 0, 0), kind="empty",
        props={"power.from": "Generator", "power.load": 100, "pump.from": "Sump", "pump.rate": 0.5})
    for path, node, source in (("player.js", "Player", PLAYER), ("leak.js", "Crack", LEAK)):
        dai.ok("script.write", project=project, path=path, source=source, attach=node)
    dai.ok("sim.start", project=project)


def room(dai, name):
    return value(dai, "water.room(scene.find('%s'))" % name)


def breath(dai):
    return value(dai, "kit.breath(scene.find('Player'))")


def eyes(dai):
    return value(dai, "node.getPos(scene.find('Eyes'))[1]")


def said(dai):
    return (value(dai, "store.get('run-said')") or "").split()


def swimming(dai, check):
    dai.ok("sim.step", ticks=240)
    check(0 < eyes(dai) < 0.6, "floating, the eyes are just above the water: %.2f" % eyes(dai))
    check(breath(dai)["air"] == 6, "with the head out the lungs are full: %s" % breath(dai))
    dai.ok("sim.step", ticks=150, hold=["c"])
    deep = eyes(dai)
    check(deep < -2, "C dives: %.2f" % deep)
    heard = [e for e in dai.ok("state.events")["events"] if e.get("a") == "underwater"]
    check(heard and heard[-1].get("b") == "on", "the ears are under water too: %s" % heard)
    check(1.5 < breath(dai)["air"] < 4.5 and breath(dai)["under"], "under water the air goes: %s" % breath(dai))
    end = dai.ok("sim.step", ticks=240, hold=["c"])["tick"]
    check(said(dai)[-3:] == ["under", "low", "out"], "the game hears of it: %s" % said(dai))
    first = dai.ok("sim.seek", tick=end)["checksum"]
    dai.ok("sim.seek", tick=end - 200)
    check(dai.ok("sim.seek", tick=end)["checksum"] == first, "a replay dives the same way")
    dai.ok("sim.step", ticks=420, hold=["space"])
    check(-0.1 < eyes(dai) < 0.6, "space comes up and stays in the water: %.2f" % eyes(dai))
    dai.ok("sim.step", ticks=60)
    check(said(dai)[-1] == "surfaced" and breath(dai)["air"] == 6, "it breathes again: %s" % said(dai))


def leaking_and_pumping(dai, check):
    opening = value(dai, "water.opening(scene.find('Crack'))")
    check(value(dai, "node.getNum(scene.find('Pane'), 'glass.cracks')") > 0.5, "the pane by the hole cracks")
    check(room(dai, "Tank") < 3, "the tank loses water through the leak: %.2f %s" % (room(dai, "Tank"), opening))
    # the pump takes what arrives, so the sump stays all but dry
    check(room(dai, "Sump") < 0.3, "the powered pump keeps the sump down: %.2f" % room(dai, "Sump"))
    value(dai, "kit.power.set(scene.find('Pump'), false)")
    before = room(dai, "Sump")
    value(dai, "water.room(scene.find('Tank'), 3)")
    dai.ok("sim.step", ticks=120)
    check(room(dai, "Sump") > before + 0.01, "without power the sump fills: %.2f %.2f" % (before, room(dai, "Sump")))


def jet(dai, check):
    check(value(dai, "node.getNum(scene.find('Crack'), 'emitter.enabled')") == 1, "water shoots out of the hole")
    check(value(dai, "node.getNum(scene.find('Crack'), 'emitter.speed')") > 1, "as fast as the head pushes it")


def swim_checks(dai, check, out_dir):
    build(dai, os.path.join(out_dir, "Swimming"))
    dai.ok("sim.step", ticks=30)
    jet(dai, check)
    swimming(dai, check)
    value(dai, "water.room(scene.find('Tank'), 3)")
    dai.ok("sim.step", ticks=60)
    leaking_and_pumping(dai, check)
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import tempfile
    import test_agent

    with tempfile.TemporaryDirectory() as tmp:
        dai = test_agent.Dai()
        swim_checks(dai, test_agent.check, tmp)
        dai.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

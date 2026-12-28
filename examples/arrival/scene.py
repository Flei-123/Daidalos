"""Arriving at a platform by boat: forty seconds of sequence, blinks as cuts, a
climb, a look down, and then the player is free. Built through the agent
commands, `dai` is anything with ok(cmd, ...).

    DAI=$PWD/build/dai python3 examples/arrival/scene.py <new folder>
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
STEPS, RISE, RUN = 12, 0.25, 0.5
DOCK_TOP, DECK_TOP = 1.0, 4.0
PLAYER_AT = [0, DECK_TOP + 0.45, -8.4]

PLAYER = """function init() {
    kit.cutscene.play("film/arrival.film", { skip: "space", hold: 1 });
}
function frame() {
    kit.cutscene.update({ player: self });
    kit.firstPerson(self, { camera: scene.find("Eyes") });
    kit.captions(scene.find("Eyes"));
}
"""

STEEL, RUST, WOOD = [0.42, 0.45, 0.5], [0.5, 0.24, 0.12], [0.45, 0.3, 0.16]


def build(dai, project):
    dai.ok("project.create", path=project)

    def add(name, **more):
        dai.ok("scene.add", project=project, name=name, **more)

    def box(name, size, position, color, **more):
        add(name, size=size, position=position, color=color, motion="static", **more)

    def part(name, parent, size, position, color):
        add(name, parent=parent, size=size, position=position, color=color, props={"rigidbody.enabled": False})

    box("Sea", [120, 0.4, 120], [0, -0.3, 0], [0.04, 0.12, 0.18])
    add("Boat", kind="empty", position=[0, 0.2, 30])
    part("Hull", "Boat", [2.6, 0.5, 5], [0, 0.1, 0], RUST)
    part("Rail left", "Boat", [0.12, 0.5, 5], [-1.3, 0.6, 0], WOOD)
    part("Rail right", "Boat", [0.12, 0.5, 5], [1.3, 0.6, 0], WOOD)
    part("Bow", "Boat", [1.2, 0.5, 0.8], [0, 0.5, -2.6], RUST)
    box("Dock", [8, 0.3, 4], [0, DOCK_TOP - 0.15, 0], STEEL)
    for i in range(STEPS):
        top = DOCK_TOP + RISE * (i + 1)
        box("Step %d" % i, [2.4, 0.12, RUN], [0, top - 0.06, -2 - RUN * (i + 0.5)], STEEL)
    box("Deck", [14, 0.3, 6], [0, DECK_TOP - 0.15, -11], STEEL)
    for i, (x, z) in enumerate(((-3.5, 1), (3.5, 1), (-6, -13), (6, -13), (-6, -9), (6, -9))):
        box("Leg %d" % i, [0.4, DECK_TOP, 0.4], [x, DECK_TOP / 2 - 0.15, z], RUST)
    box("Tower", [2, 6, 2], [-4, DECK_TOP + 3, -12.5], RUST)
    box("Buoy", [1, 1, 1], [5, 0.4, -3], [0.9, 0.45, 0.05])
    add("Player", size=[0.5, 0.9, 0.5], position=PLAYER_AT, motion="dynamic")
    add("Eyes", kind="camera", position=[0, PLAYER_AT[1] + 1.1, PLAYER_AT[2]], tag="MainCamera")

    os.makedirs(os.path.join(project, "film"), exist_ok=True)
    with open(os.path.join(HERE, "arrival.film")) as source:
        with open(os.path.join(project, "film", "arrival.film"), "w") as target:
            target.write(source.read())
    dai.ok("script.write", project=project, path="player.js", source=PLAYER, attach="Player")


if __name__ == "__main__":
    sys.path.insert(0, os.path.join(HERE, "..", "..", "tests"))
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    build(session, os.path.abspath(sys.argv[1]))
    session.close()

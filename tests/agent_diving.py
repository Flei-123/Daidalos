"""Water seen from inside, rooms that flood and diving (docs/DIVING.md), through build/dai.

A glass lift goes from the deck through the water line down in one piece; beside it a
breached room fills through an open door while the one behind a shut door stays dry.

    tests/agent_diving.py [dai] --pictures DIR      keeps the pictures for a look at them
"""
import os

RIDE_SECONDS = 14
STEP = 6                    # ticks between two pictures of the ride
BIGGEST_STEP = 16.0         # mean change of brightness between two of them, of 255

LIFT_JS = """
function moveFloors() {
    kit.lift(self, { floors: [{ name: "Deck", y: 3 }, { name: "Deep", y: -9.4 }],
                     speed: 2, accel: 1 });
}
function frame() { if (game.tick() === 30) kit.liftCall(self, 1); }
"""


def glass(project):
    folder = os.path.join(project, "assets", "materials")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "pane.daimat"), "w") as f:
        f.write("daidalos-material 1\ntransparency 0.93\ncolor 0.82 0.95 0.92\nroughness 0.02\n")


def add(dai, project, name, size=None, position=(0, 0, 0), kind="box", color=(0.5, 0.5, 0.5),
        motion="static", props=None, **more):
    args = dict(project=project, name=name, kind=kind, position=list(position), **more)
    if size:
        args["size"] = list(size)
    if kind in ("box", "sphere", "capsule", "cylinder"):
        args.update(color=list(color), motion=motion)
    if props:
        args["props"] = props
    dai.ok("scene.add", **args)


def build_lift(dai, project):
    add(dai, project, "Lift", (2.4, 0.2, 2.4), (0, 3, 0), color=(0.45, 0.35, 0.1), motion="kinematic")
    walls = (("WallL", (0.05, 2.6, 2.4), (-1.2, 1.4, 0)), ("WallR", (0.05, 2.6, 2.4), (1.2, 1.4, 0)),
             ("WallB", (2.4, 2.6, 0.05), (0, 1.4, 1.2)), ("WallF", (2.4, 2.6, 0.05), (0, 1.4, -1.2)))
    for name, size, at in walls:
        add(dai, project, name, size, at, parent="Lift", props={"material": "materials/pane.daimat"})
    add(dai, project, "Roof", (2.6, 0.12, 2.6), (0, 2.75, 0), parent="Lift", color=(0.3, 0.3, 0.3))
    add(dai, project, "Cabin", position=(0, 1.4, 0), kind="empty", parent="Lift",
        props={"room.size": [2.4, 2.7, 2.4]})
    add(dai, project, "Camera", position=(0.5, 1.6, 0.7), kind="camera", parent="Lift", look_at=[9, -7.5, -3])


def build_rooms(dai, project):
    """Three rooms side by side, open towards +z so that one sees into them."""
    for i, name in enumerate(("RoomA", "RoomB", "RoomC")):
        x = 8 + 6 * i
        add(dai, project, name, position=(x, -8, -5), kind="empty",
            props={"room.size": [5.8, 3, 4.6], "water.clarity": 9, "water.color": [0.06, 0.22, 0.2]})
        add(dai, project, name + "Floor", (6, 0.3, 5), (x, -9.65, -5), color=(0.35, 0.3, 0.26))
        add(dai, project, name + "Back", (6, 3, 0.2), (x, -8, -7.4), color=(0.55, 0.55, 0.5))
        add(dai, project, name + "Top", (6, 0.2, 5), (x, -6.4, -5), color=(0.25, 0.25, 0.25))
        add(dai, project, name + "Mark", (0.5, 2.2, 0.2), (x, -8.4, -7.2), color=(0.8, 0.25, 0.1))
        add(dai, project, name + "Lamp", position=(x, -6.8, -4), kind="light", intensity=2.5, range=9)
    for i, x in enumerate((5, 11, 17, 23)):
        add(dai, project, "Wall%d" % i, (0.2, 3, 1.6), (x, -8, -6.6), color=(0.4, 0.42, 0.45))
    add(dai, project, "Breach", position=(5.1, -8.8, -4.5), kind="empty",
        props={"opening.a": "RoomA", "opening.size": [0.5, 0.5, 0], "opening.open": 1})
    for name, x, a, b, open_ in (("DoorAB", 11, "RoomA", "RoomB", 1), ("DoorBC", 17, "RoomB", "RoomC", 0)):
        add(dai, project, name, position=(x, -8.4, -5), kind="empty",
            props={"opening.a": a, "opening.b": b, "opening.size": [1.2, 2.2, 0], "opening.open": open_})
    add(dai, project, "Barrel", (0.7, 0.9, 0.7), (9, -9, -4), color=(0.85, 0.6, 0.05), motion="dynamic",
        props={"float.enabled": 1})


def build(dai, project):
    dai.ok("project.create", path=project)
    glass(project)
    add(dai, project, "Sea", (400, 0, 400), kind="water",
        props={"water.seaHeight": 0.5, "water.seaLength": 14, "water.clarity": 22,
               "water.color": [0.03, 0.19, 0.24], "water.deepColor": [0.004, 0.03, 0.06]})
    add(dai, project, "Sun", position=(30, 60, 40), kind="light", light="sun", intensity=2.2, look_at=[0, 0, 0])
    add(dai, project, "Bed", (120, 1, 120), (0, -14, 0), color=(0.45, 0.4, 0.3))
    add(dai, project, "Deck", (8, 0.4, 8), (-5.4, 2.8, 0), color=(0.3, 0.32, 0.34))
    for i, (x, z) in enumerate(((-3, -6), (3, -9), (-8, -12), (10, -14), (-9, 2), (4, 8))):
        add(dai, project, "Leg%d" % i, (0.9, 20, 0.9), (x, -6, z), color=(0.6, 0.35, 0.08))
    build_lift(dai, project)
    build_rooms(dai, project)
    dai.ok("script.write", project=project, path="lift.js", source=LIFT_JS, attach="Lift")
    dai.ok("sim.start", project=project)


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def brightness(path):
    from test_agent import mean_colour

    return sum(mean_colour(path)) / 3.0


def shot(dai, folder, name, **args):
    path = os.path.join(folder, name + ".png")
    dai.ok("render.shot", out=path, width=480, height=270, **args)
    return path


def ride(dai, check, folder):
    """Picture after picture down through the water line: nothing jumps, the cabin stays dry."""
    means, wet, end = [], [], 0
    for i in range(RIDE_SECONDS * 60 // STEP):
        end = dai.ok("sim.step", ticks=STEP)["tick"]
        means.append(brightness(shot(dai, folder, "ride%03d" % i)))
        wet.append(value(dai, "water.depth(node.getPos(scene.find('Lift')).map(function (v, i) {"
                              " return i === 1 ? v + 1 : v; })) !== null"))
    eye = value(dai, "node.getPos(scene.find('Lift'))[1]")
    check(eye < -9, "the lift has arrived below: %.1f" % eye)
    check(not any(wet), "the cabin stays dry all the way down")
    steps = [abs(b - a) for a, b in zip(means, means[1:])]
    check(max(steps) < BIGGEST_STEP, "no picture jumps on the way down: %.1f" % max(steps))
    check(min(means) > 4, "no black picture: %.1f" % min(means))
    return end


def room(dai, name):
    return value(dai, "water.room(scene.find('%s'))" % name)


def flooding(dai, check, end):
    a, b, c = room(dai, "RoomA"), room(dai, "RoomB"), room(dai, "RoomC")
    check(a > 0.3 and b > 0.1, "the breached room fills, and through the open door the next: %.2f %.2f" % (a, b))
    check(c == 0, "behind the shut door it stays dry: %.2f" % c)
    held = value(dai, "water.opening(scene.find('DoorBC'))")
    check(held["held"] and held["load"] > 600, "the water holds the shut door: %.0f N" % held["load"])
    barrel = value(dai, "node.getPos(scene.find('Barrel'))[1]")
    check(barrel > -9.0 - 0.01, "the barrel floats in the flooding room: %.2f" % barrel)
    first = dai.ok("sim.seek", tick=end)["checksum"]
    dai.ok("sim.seek", tick=end - 200)
    again = dai.ok("sim.seek", tick=end)["checksum"]
    check(first == again, "a replay floods the same way: %s %s" % (first, again))


def views(dai, folder):
    """Pictures for a look at them: under water, half in, from below and inside a room."""
    shot(dai, folder, "under", eye=[-4, -4, 9], target=[8, -8, -4])
    level = value(dai, "water.height(0, 14)")
    shot(dai, folder, "half", eye=[0, level, 14], target=[2, level - 0.6, 0])
    shot(dai, folder, "up", eye=[2, -5, 8], target=[2, 1, 0])
    shot(dai, folder, "room", eye=[9.8, -7.2, -3.2], target=[6, -9, -6])
    shot(dai, folder, "rooms", eye=[14, -7.5, 8], target=[14, -8.3, -5])
    shot(dai, folder, "inroom", eye=[9.5, -9.2, -3.5], target=[6, -8.6, -5.5])
    shot(dai, folder, "above", eye=[-14, 9, 16], target=[2, -3, -2])


def diving_checks(dai, check, out_dir, folder=None):
    project = os.path.join(out_dir, "Diving")
    folder = folder or os.path.join(out_dir, "pictures")
    os.makedirs(folder, exist_ok=True)
    build(dai, project)
    end = ride(dai, check, folder)
    views(dai, folder)
    flooding(dai, check, end)
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import tempfile
    import test_agent

    pictures = sys.argv[sys.argv.index("--pictures") + 1] if "--pictures" in sys.argv else None
    with tempfile.TemporaryDirectory() as tmp:
        dai = test_agent.Dai()
        diving_checks(dai, test_agent.check, tmp, pictures)
        dai.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

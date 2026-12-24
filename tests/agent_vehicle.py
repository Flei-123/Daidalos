"""A car and four surfaces built through build/dai alone, driven and replayed.

Also takes pictures of the drive when run on its own:

    python3 tests/agent_vehicle.py <picture dir>
"""
import math
import os

DRIVE_JS = """function frame() {
    var back = input.key("s"), rolling = self.vehicle.speed > 0.5;
    self.vehicle.drive((input.key("w") ? 1 : 0) - (back && !rolling ? 1 : 0),
                       (input.key("d") ? 1 : 0) - (input.key("a") ? 1 : 0),
                       back && rolling ? 1 : 0,
                       input.key("space") ? 1 : 0);
}
"""

GROUND = [("Asphalt", "asphalt", 0, [0.18, 0.18, 0.2]),
          ("Gravel", "gravel", -12, [0.55, 0.45, 0.3]),
          ("Grass", "grass", 12, [0.2, 0.45, 0.15])]

# label, ticks, keys held
DRIVE = [("rest", 60, []), ("throttle", 240, ["w"]), ("steer right", 45, ["w", "d"]),
         ("steer left", 70, ["w", "a"]), ("straight", 30, ["w"]),
         ("full brake", 90, ["s"]), ("handbrake", 60, ["w", "space"])]


def add_ground(dai, project):
    for name, surface, x, color in GROUND:
        dai.ok("scene.add", project=project, name=name, position=[x, -0.5, -140], size=[12, 1, 320],
               motion="static", color=color, props={"rigidbody.surface": surface})
    dai.ok("scene.add", project=project, name="IcePatch", position=[0, -0.49, -75], size=[12, 1, 30],
           motion="static", color=[0.75, 0.88, 0.95], props={"rigidbody.surface": "ice"})
    for i in range(16):
        dai.ok("scene.add", project=project, name="Post%d" % i, size=[0.2, 1, 0.2], motion="static",
               position=[6.2 if i % 2 else -6.2, 0.5, 10 - 9 * (i // 2)], color=[0.95, 0.5, 0.1])


def add_car(dai, project):
    dai.ok("scene.add", project=project, name="Car", position=[0, 0.9, 6], size=[1.7, 0.5, 3.8],
           motion="dynamic", color=[0.8, 0.12, 0.1],
           props={"vehicle.enabled": 1, "rigidbody.density": 420})
    dai.ok("scene.add", project=project, name="Cabin", parent="Car", kind="box", position=[0, 0.45, 0.4],
           size=[1.5, 0.45, 1.8], color=[0.15, 0.2, 0.28], props={"rigidbody.enabled": False})
    for name, x, z in [("WheelFL", -0.85, -1.3), ("WheelFR", 0.85, -1.3),
                       ("WheelRL", -0.85, 1.3), ("WheelRR", 0.85, 1.3)]:
        props = {"wheel.enabled": 1}
        props.update({"wheel.steer": 28} if z < 0 else {"wheel.driven": 1, "wheel.handbrake": 1})
        dai.ok("scene.add", project=project, name=name, parent="Car", kind="cylinder",
               position=[x, -0.45, z], size=[0.7, 0.28, 0.7], rotation=[0, 0, 90],
               color=[0.04, 0.04, 0.04], props=props)


def build(dai, project):
    dai.ok("project.create", path=project)
    add_ground(dai, project)
    add_car(dai, project)
    dai.ok("scene.add", project=project, name="Camera", kind="camera", position=[10, 6, 14],
           look_at=[0, 0, 0])
    # A sun is aimed at where its light comes from.
    dai.ok("scene.add", project=project, name="Sun", kind="light", light="sun", look_at=[3, 8, 5],
           intensity=1.2)
    dai.ok("script.write", project=project, path="drive.js", source=DRIVE_JS, attach="Car")


def query_car(dai):
    answer = dai.ok("state.query", nodes=["Car", "Cabin"], detail=True)
    nodes = {node["name"]: node for node in answer["nodes"]}
    return answer["checksum"], dict(nodes["Car"], cabin=nodes["Cabin"]["pos"])


def shoot(dai, project, pictures, label):
    x, y, z = query_car(dai)[1]["pos"]
    dai.ok("render.shot", project=project, target=[x, y, z], eye=[x + 7, y + 3.5, z + 7],
           out=os.path.join(pictures, "drive_%s.png" % label.replace(" ", "_")), width=960, height=540)


def drive(dai, project, pictures=None):
    """Returns the car after every leg of the drive and the final checksum."""
    dai.ok("sim.start", project=project)
    legs = {}
    for label, ticks, keys in DRIVE:
        dai.ok("sim.step", ticks=ticks, hold=keys)
        checksum, legs[label] = query_car(dai)
        if pictures:
            shoot(dai, project, pictures, label)
    errors = dai.ok("state.errors")["errors"]
    dai.ok("sim.stop")
    return legs, checksum, errors


def describe(label, node):
    vehicle = node["vehicle"]
    print("%-12s pos %7.2f %5.2f %8.2f  speed %6.2f m/s  gear %d  contact %d  sliding %d" % (
        label, *node["pos"], vehicle["speed"], vehicle["gear"],
        sum(w["contact"] for w in vehicle["wheels"]), sum(w["sliding"] for w in vehicle["wheels"])))


def vehicle_checks(dai, check, tmp, pictures=None):
    project = os.path.join(tmp, "Drive")
    build(dai, project)
    legs, first, errors = drive(dai, project, pictures)
    for label, node in legs.items():
        describe(label, node)
    speed = {label: node["vehicle"]["speed"] for label, node in legs.items()}
    check(sum(w["contact"] for w in legs["rest"]["vehicle"]["wheels"]) == 4, "the car stands on 4 wheels")
    check(abs(speed["rest"]) < 0.2 and speed["throttle"] > 5, "throttle accelerates: %s" % speed)
    check(legs["steer right"]["pos"][0] > legs["throttle"]["pos"][0] + 0.5,
          "d steers to +X: %s" % legs["steer right"]["pos"])
    check(speed["full brake"] < speed["straight"] - 3, "s brakes: %s" % speed)
    for label, node in legs.items():
        check(sum(w["contact"] for w in node["vehicle"]["wheels"]) >= 3, "%s: the car left the ground" % label)
        check(0.3 < math.dist(node["pos"], node["cabin"]) < 0.8, "%s: the cabin rides on the car: %s %s"
              % (label, node["pos"], node["cabin"]))
    check(not errors, "drive script errors: %s" % errors)
    _, second, _ = drive(dai, project)
    check(first == second, "the same keys replay to the same checksum: %s, %s" % (first, second))


if __name__ == "__main__":
    import sys
    import tempfile

    if len(sys.argv) != 2:
        sys.exit(__doc__)
    # test_agent reads argv[1] as the path of dai, so take ours out first.
    pictures_dir = os.path.abspath(sys.argv.pop(1))
    os.makedirs(pictures_dir, exist_ok=True)
    import test_agent

    session = test_agent.Dai()
    with tempfile.TemporaryDirectory(prefix="dai-drive-") as scratch:
        vehicle_checks(session, test_agent.check, scratch, pictures_dir)
        session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

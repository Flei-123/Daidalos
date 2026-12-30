"""physics.raycast in behaviours, through build/dai."""
import os


def box(dai, project, name, size, position, motion="static"):
    dai.ok("scene.add", project=project, name=name, size=size, position=position, motion=motion,
           color=[0.5, 0.5, 0.5])


def build_hall(dai, project):
    """Two halves split by a wall with one door in it."""
    dai.ok("project.create", path=project)
    box(dai, project, "Floor", [12, 1, 12], [0, -0.5, 0])
    box(dai, project, "WallLeft", [5, 3, 0.4], [-3.5, 1.5, 0])
    box(dai, project, "WallRight", [5, 3, 0.4], [3.5, 1.5, 0])
    box(dai, project, "Door", [2, 3, 0.4], [0, 1.5, 0], motion="kinematic")
    box(dai, project, "Crate", [1, 1, 1], [0, 0.5, 4], motion="dynamic")
    dai.ok("scene.add", project=project, name="Camera", kind="camera", position=[0, 14, 6],
           look_at=[0, 0, 0])


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def rays(dai, check):
    at_crate = value(dai, "var h = physics.raycast([0, 0.5, 5.5], [0, 0, -1], 20); "
                          "[h.node.name, h.distance, h.point[2], h.normal[2]]")
    check(at_crate[0] == "Crate" and abs(at_crate[1] - 1.0) < 0.05 and at_crate[3] > 0.99,
          "a ray hits the crate from outside: %s" % at_crate)
    past = value(dai, "physics.raycast([0, 0.5, 5.5], [0, 0, -1], 20, "
                      "{ignore: scene.find('Crate')}).node.name")
    check(past == "Door", "an ignored node is passed through: %s" % past)
    fixed = value(dai, "physics.raycast([0, 0.5, 5.5], [0, 0, -1], 20, {fixed: true}).node.name")
    check(fixed == "Door", "a ray for fixed things passes the crate: %s" % fixed)
    check(value(dai, "physics.raycast([0, 5, 5], [0, 1, 0], 20)") is None, "a ray into the sky hits nothing")


def rays_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "RayHall")
    build_hall(dai, project)
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=5)
    rays(dai, check)
    check(dai.ok("state.errors")["errors"] == [], "no script errors around rays")
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    rays_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

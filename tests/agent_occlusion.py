"""Occlusion culling (docs/OCCLUSION.md): the same pictures with it and without,
also through a doorway and through glass, and fewer things drawn."""
import os

import parts_world as tower
from agent_seams import PANE

# eye, target: in the shaft, at the doorway, past the wall, close to a wall, high above
VIEWS = [([0, 1.7, 0], [12, 1.0, 0]),
         ([2.5, 1.7, 0.6], [12, 0.5, -1.5]),
         ([3.0, 1.6, -3.0], [12, 0.8, 3.0]),
         ([4.6, 1.5, 3.2], [5.0, 1.5, -6.0]),
         ([-14, 9, 16], [8, 0, 0]),
         ([5.6, 1.7, 0], [3, 1.2, 0.2])]


def picture(dai, out_dir, name, view, occlusion):
    path = os.path.join(out_dir, name + ".png")
    dai.ok("render.shot", out=path, eye=view[0], target=view[1], fov=70, width=480, height=270,
           occlusion=occlusion)
    with open(path, "rb") as f:
        return f.read()


def occlusion_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "Hidden")
    tower.build(dai, project, props=40)
    os.makedirs(os.path.join(project, "assets"), exist_ok=True)
    with open(os.path.join(project, "assets", "pane.daimat"), "w") as out:
        out.write(PANE)
    dai.ok("scene.add", project=project, scene=tower.part_scene(0), name="Pane", size=[0.05, 1.6, 1.0],
           position=[4.2, 1.2, 2.5], motion="static", color=[0.7, 0.85, 0.9],
           props={"material": "pane.daimat"})
    dai.ok("sim.start", project=project)
    dai.ok("script.eval", code="kit.parts.load('Floor1')")
    dai.ok("sim.step", ticks=40)
    hidden = 0
    for i, view in enumerate(VIEWS):
        culled = picture(dai, out_dir, "culled%d" % i, view, True)
        whole = picture(dai, out_dir, "whole%d" % i, view, False)
        check(culled == whole, "view %d looks the same with occlusion culling" % i)
        seen = dai.ok("perf", ticks=1, eye=view[0], target=view[1], fov=70, width=480, height=270)
        print("  view %d: %d drawn, %d hidden" % (i, seen["drawn"], seen["hidden"]))
        hidden = max(hidden, seen["hidden"])
    check(hidden >= 20, "a wall hides the crates behind it: %d" % hidden)
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    occlusion_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

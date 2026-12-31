"""Long work inside a scene load leaves the loading picture moving (src/game/loading.cpp): `perf`
reports the longest gap a player saw, here over a change into a scene whose particles take long
to simulate ahead.

    DAI=build/dai python3 tests/agent_loading_gaps.py <out folder>
"""
import os

SIZE = dict(width=160, height=90)
NEXT = "scenes/smoke.daidalos"
# Relative to the load, so that a busy machine does not decide: without the loading picture the
# gap is nearly all of it.
LARGEST_SHARE = 0.5


def build(dai, project):
    dai.ok("project.create", path=project)
    dai.ok("scene.create", project=project, scene=NEXT)
    dai.ok("scene.add", project=project, scene=NEXT, name="Ground", size=[20, 1, 20], position=[0, -0.5, 0],
           motion="static")
    dai.ok("scene.add", project=project, scene=NEXT, name="Smoke", kind="empty", position=[0, 4, 0],
           props={"emitter.enabled": 1, "emitter.rate": 4000, "emitter.life": 3, "emitter.warmup": 20,
                  "emitter.collide": 1, "emitter.gravity": -2})


def gap_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "Gaps")
    build(dai, project)
    dai.ok("sim.start", project=project)
    dai.ok("perf", ticks=2, **SIZE)
    dai.ok("script.eval", code='game.changeScene("%s")' % NEXT)
    loads = dai.ok("perf", ticks=3, **SIZE)["loads"]
    if check(len(loads) == 1, "perf reports the load of the scene change: %s" % loads):
        total, gap = loads[0]["total_ms"], loads[0]["longest_gap_ms"]
        check(gap < LARGEST_SHARE * total,
              "the loading picture keeps moving: longest gap %.0f ms of %.0f ms" % (gap, total))
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    gap_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

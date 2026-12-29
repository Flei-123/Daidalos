"""The pipeline gate (docs/STREAMING.md): once a scene is loaded nothing is compiled any
more, whatever comes on later - steam, rain, a decal, a floor with its own materials."""
import os

import warm_world

SIZE = dict(width=320, height=180)


def warm_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "Warm")
    warm_world.build(dai, project)
    dai.ok("sim.start", project=project)
    first = dai.ok("perf", ticks=1, **SIZE)
    check(first["pipeline_build_ms"] == 0, "the first picture compiles nothing: %s ms" % first["pipeline_build_ms"])
    for label, code, ticks in warm_world.SWITCHES:
        dai.ok("script.eval", code=code)
        cost = dai.ok("perf", ticks=ticks, **SIZE)["pipeline_build_ms"]
        check(cost == 0, "%s compiles nothing in play: %s ms" % (label, cost))
    check(dai.ok("script.eval", code="kit.parts.state('Floor3')")["value"] == "ready", "the floor has arrived")
    dai.ok("sim.stop")

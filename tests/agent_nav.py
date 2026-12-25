"""Walkable ground (nav.*, nav.info/path/map), through build/dai."""
import os

from agent_rays import build_hall, value


def paths(dai, check):
    closed = dai.ok("nav.path", **{"from": [0, 0, 4.9], "to": [0, 0, -4]})
    check(closed["result"] == "partial", "a shut door stops the way: %s" % closed["result"])
    value(dai, "node.setPos(scene.find('Door'), 0, 1.5, -20)")
    dai.ok("sim.step", ticks=2)
    opened = dai.ok("nav.path", **{"from": [0, 0, 4.9], "to": [0, 0, -4]})
    check(opened["result"] == "complete" and 8 < opened["length"] < 11,
          "the open door lets it through: %s %s" % (opened["result"], opened["length"]))
    script = value(dai, "var p = nav.path([0, 0, 4.9], [0, 0, -4]); [p.complete, p.points.length]")
    check(script[0] is True and script[1] >= 1, "nav.path in a behaviour: %s" % script)
    check(value(dai, "nav.nearest([0, 2, 0]) !== null"), "nav.nearest finds the floor")


def pictures(dai, check, out_dir):
    info = dai.ok("nav.info")
    check(info["points"] > 1000 and info["cells"][0] >= 48, "nav.info: %s" % info)
    path = os.path.join(out_dir, "nav_map.png")
    answer = dai.ok("nav.map", out=path, **{"from": [0, 0, 4.9], "to": [0, 0, -4]})
    check(os.path.getsize(path) > 100 and answer["result"] == "complete", "nav.map writes its picture")
    dai.error("E_NOT_FOUND", "nav.path", **{"from": "Nobody", "to": [0, 0, 0]})
    again = dai.ok("nav.info")["checksum"]
    dai.ok("sim.seek", tick=0)
    value(dai, "node.setPos(scene.find('Door'), 0, 1.5, -20)")
    dai.ok("sim.step", ticks=2)
    check(dai.ok("nav.info")["checksum"] == again, "the same ground after a rewind")


def nav_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "Hall")
    build_hall(dai, project)
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=5)
    paths(dai, check)
    pictures(dai, check, out_dir)
    check(dai.ok("state.errors")["errors"] == [], "no script errors around paths")
    dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    nav_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

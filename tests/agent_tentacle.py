"""Tentacles in the running game (kit.tentacle): reaches, winds round a post without
passing through it, repeats on a replay, and a film draws the bent arm. A chain on a spline
(kit.spline, a "spline" track of a recipe) lies where its handles are. Driven through
build/dai, part of tests/test_agent.py.
"""
import json
import math
import os
import sys

RECIPE = {
    "name": "arm",
    "skeleton": [{"chain": "arm", "pos": [0, 0, 0], "to": [0, 2.4, 0], "joints": 25, "radius": [0.11, 0.02]}],
    "materials": {"skin": {"color": [0.9, 0.9, 0.9]}},
    "parts": [{"name": "arm", "material": "skin",
               "shape": {"type": "loft", "path": ["arm*"], "rings": 60, "segments": 10,
                         "radius": [[0, 0.11], [1, 0.01]]}}],
    "bake": {"size": 128, "ao_rays": 0},
}

# Seconds 0-1 idle, 1-5 reach, 5-11 round the post, then below the floor: first it is solid, from 15 on nothing is.
SCRIPT = """
let clock = 0.0;
function frame() {
    clock += state.dt;
    var options = {};
    if (clock > 11) options = { target: [0.8, -0.8, 0.5], through: clock > 15 ? "all" : [] };
    else if (clock > 5) options.wrap = { at: [0.9, 1.1, 0], radius: 0.15 };
    else if (clock > 1) options.target = [-0.7, 1.4, 0.8];
    kit.tentacle(self, options);
}
"""

FILM = """
size 256x144
fps 20
scene scenes/main.daidalos
effects look=plain quality=low

shot reach 0 4
  cam.eye 0,1.4,4.5
  cam.target 0,1.1,0
  cam.lens 50
"""

POST = (0.9, 0.0)
POST_RADIUS = 0.15


def joints(dai):
    code = "JSON.stringify(kit.tentacleJoints(scene.find('Arm')))"
    return json.loads(dai.ok("script.eval", code=code)["value"])


def inside_post(points):
    """How deep a joint is inside the post, m."""
    return max(POST_RADIUS - math.hypot(p[0] - POST[0], p[2] - POST[1]) for p in points[2:])


def turned_round_post(points):
    total, last = 0.0, None
    for p in points:
        angle = math.atan2(p[2] - POST[1], p[0] - POST[0])
        if last is not None and math.hypot(p[0] - POST[0], p[2] - POST[1]) < 0.45:
            total += (angle - last + math.pi) % (2 * math.pi) - math.pi
        last = angle
    return abs(total)


def build(dai, project):
    dai.ok("project.create", path=project)
    recipe = os.path.join(project, "arm.json")
    with open(recipe, "w") as f:
        json.dump(RECIPE, f)
    dai.ok("model.build", recipe=recipe, out=os.path.join(project, "assets", "arm.glb"))
    dai.ok("scene.add", project=project, name="Floor", position=[0, -0.5, 0], size=[12, 1, 12], motion="static")
    dai.ok("scene.add", project=project, name="Post", kind="cylinder", position=[POST[0], 1.1, POST[1]],
           size=[2 * POST_RADIUS, 2.2, 2 * POST_RADIUS], motion="static")
    dai.ok("scene.add", project=project, name="Arm", position=[0, 0, 0], motion="static",
           props={"node.asset": "arm.glb", "collider.enabled": 0})
    dai.ok("script.write", project=project, path="arm.js", source=SCRIPT, attach="Arm")


def behaviour(dai, check, project):
    dai.ok("sim.start", project=project)
    deepest = 0.0
    for tick in range(30, 601, 30):
        dai.ok("sim.step", ticks=30)
        points = joints(dai)
        deepest = max(deepest, inside_post(points))
        if tick == 300:
            off = math.dist(points[-1], (-0.7, 1.4, 0.8))
            check(off < 0.12, "the tip reaches its target: %.2f m off" % off)
    end = joints(dai)
    lengths = [math.dist(a, b) for a, b in zip(end, end[1:])]
    check(len(end) == 25 and max(abs(v - 0.1) for v in lengths) < 1e-3, "the arm keeps its lengths")
    check(turned_round_post(end) > 4.2, "it winds round the post: %.2f rad" % turned_round_post(end))
    check(deepest < 0.01, "it never passes into the post: %.3f m" % deepest)
    dai.ok("sim.seek", tick=200)
    dai.ok("sim.seek", tick=600)
    check(max(math.dist(a, b) for a, b in zip(end, joints(dai))) < 1e-4, "a replay repeats")
    dai.ok("sim.seek", tick=890)
    above = joints(dai)[-1][1]
    dai.ok("sim.seek", tick=1200)
    below = joints(dai)[-1][1]
    check(above > -0.05 and below < -0.7, "the floor stops it, unless nothing may: %.2f m, %.2f m" % (above, below))
    check(dai.ok("state.errors")["errors"] == [], "no script errors")


SPLINE_SCRIPT = """
function frame() {
    var points = [scene.find("A"), scene.find("B")];
    for (var i = 1; i <= 12; ++i) points.push([1 + 0.2 * i, 1.8, 0]);     // more numbers than a call once took
    kit.spline(self, points);
}
"""


def spline_follows_handles(dai, check, project):
    dai.ok("project.create", path=project)
    recipe = os.path.join(project, "arm.json")
    clip = {"name": "bow", "duration": 1, "tracks": [{"spline": "arm", "keys": [
        [0, [0, 1.2, 0], [0, 2.4, 0]], [1, [0, 1, 0], [1.2, 1.4, 0]]]}]}
    with open(recipe, "w") as f:
        json.dump({**RECIPE, "clips": [clip]}, f)
    dai.ok("model.build", recipe=recipe, out=os.path.join(project, "assets", "arm.glb"))
    for name, at in (("A", [0.2, 0.8, 0]), ("B", [1.0, 1.6, 0])):
        dai.ok("scene.add", project=project, name=name, kind="sphere", position=at, size=[0.1] * 3, motion="kinematic",
               props={"collider.enabled": 0})
    dai.ok("scene.add", project=project, name="Arm", position=[0, 0, 0], motion="static",
           props={"node.asset": "arm.glb", "collider.enabled": 0})
    dai.ok("script.write", project=project, path="arm.js", source=SPLINE_SCRIPT, attach="Arm")
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=2)

    def nearest(place):
        return min(math.dist(p, place) for p in joints(dai))

    check(max(nearest((0.2, 0.8, 0)), nearest((1.0, 1.6, 0))) < 0.06, "the chain runs through its handles")
    check(joints(dai)[-1][0] > 1.2 and abs(joints(dai)[-1][1] - 1.8) < 0.1, "and on along the points after them")
    dai.ok("script.eval", code="node.setPos(+scene.find('A'), -0.4, 0.8, 0.2)")
    dai.ok("sim.step", ticks=2)
    check(nearest((-0.4, 0.8, 0.2)) < 0.06, "a moved handle takes the chain along")
    check(dai.ok("state.errors")["errors"] == [], "no script errors on a spline")


def film_shows_it(dai, check, project, png_samples):
    with open(os.path.join(project, "reach.film"), "w") as f:
        f.write(FILM)
    pictures = []
    for name, at in (("rest", 0), ("reach", 3.5)):
        out = os.path.join(project, "shot_" + name)
        dai.ok("film.render", project=project, film="reach.film", out=out, samples=1, **{"from": at, "to": at + 0.02})
        pictures.append(os.path.join(out, sorted(f for f in os.listdir(out) if f.endswith(".png"))[0]))
    a, b = (png_samples(p, 1)[2] for p in pictures)
    changed = sum(1 for x, y in zip(a, b) if abs(x[0] - y[0]) > 24)
    check(changed > 200, "a film draws the pose the behaviour gave: %d pixels changed" % changed)


def tentacle_checks(dai, root, check, png_samples):
    project = os.path.join(root, "tentacle_arm")
    build(dai, project)
    behaviour(dai, check, project)
    film_shows_it(dai, check, project, png_samples)
    spline_follows_handles(dai, check, os.path.join(root, "spline_arm"))


if __name__ == "__main__":
    import tempfile

    import test_agent

    agent = test_agent.Dai()
    with tempfile.TemporaryDirectory() as folder:
        tentacle_checks(agent, folder, test_agent.check, test_agent.png_samples)
        agent.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

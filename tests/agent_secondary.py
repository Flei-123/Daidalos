"""Secondary motion seen in a film: a tail still swings when its model has stopped,
comes to rest, and the same film gives the same pictures. Part of tests/agent_motion.py.
"""
import json
import os

PUP = {
    "name": "pup",
    "skeleton": [{"name": "root", "pos": [0, 1, 0], "radius": 0.2},
                 {"name": "tail1", "parent": "root", "pos": [0, 1, -0.4], "radius": 0.08},
                 {"name": "tail2", "parent": "tail1", "pos": [0, 1, -0.9], "radius": 0.07},
                 {"name": "tail3", "parent": "tail2", "pos": [0, 1, -1.4], "radius": 0.06}],
    "materials": {"hide": {"color": [0.9, 0.9, 0.9]}},
    "parts": [{"name": "pup", "material": "hide", "triangles": 1500,
               "shape": {"type": "body", "cell": 0.03, "blend": 0.08, "bones": ["root", "tail1", "tail2", "tail3"]}}],
    "clips": [{"name": "rest", "duration": 1, "tracks": [{"joint": "root", "keys": [[0, 0, 0, 0], [1, 0, 0, 0]]}]}],
    "bake": {"size": 128, "ao_rays": 0},
}

FILM = """
size 256x144
fps 20
scene scenes/main.daidalos
effects look=plain quality=low

shot stop 0 3
  Pup.anim rest
  Pup.transform.position %s
  cam.eye 0,5,-0.69
  cam.target 0,1,-0.7
  cam.lens 60
"""

MOVED = "0:-2,0,0 0.5:0,0,0 3:0,0,0"
STOOD = "0,0,0"


def different(png_samples, one, other):
    a, b = png_samples(one, 1)[2], png_samples(other, 1)[2]
    return sum(1 for x, y in zip(a, b) if abs(x[0] - y[0]) > 24)


def still(dai, project, film, name, at):
    out = os.path.join(project, "shot_" + name)
    dai.ok("film.render", project=project, film=film, out=out, samples=1, **{"from": at, "to": at + 0.02})
    return os.path.join(out, sorted(f for f in os.listdir(out) if f.endswith(".png"))[0])


def secondary_checks(dai, root, check, png_samples):
    project = os.path.join(root, "secondary_pup")
    dai.ok("project.create", path=project)
    recipe = os.path.join(project, "pup.json")
    with open(recipe, "w") as f:
        json.dump(PUP, f)
    dai.ok("model.build", recipe=recipe, out=os.path.join(project, "assets", "pup.glb"))
    dai.ok("scene.add", project=project, name="Pup", position=[0, 0, 0], motion="static",
           props={"node.asset": "pup.glb"})
    for name, path in (("moved", MOVED), ("stood", STOOD)):
        with open(os.path.join(project, name + ".film"), "w") as f:
            f.write(FILM % path)
    pictures = {(film, at): still(dai, project, film + ".film", "%s_%d" % (film, i), at)
                for film in ("moved", "stood") for i, at in enumerate((0.6, 2.8))}
    swinging = different(png_samples, pictures["moved", 0.6], pictures["stood", 0.6])
    rested = different(png_samples, pictures["moved", 2.8], pictures["stood", 2.8])
    check(swinging > 60, "the tail still swings after its model stopped (%d pixels)" % swinging)
    check(rested * 4 < swinging, "the tail comes to rest (%d pixels, %d while swinging)" % (rested, swinging))
    again = still(dai, project, "moved.film", "again", 0.6)
    check(different(png_samples, pictures["moved", 0.6], again) == 0, "the same film gives the same swing")

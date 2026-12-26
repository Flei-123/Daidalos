"""Fire, smoke and snow as an agent makes them: from the command line, a film and a
script. The night around them is black, so what they light shows in the picture."""
import os

OUT_JS = """function frame() {
    node.setNum(scene.find("Fire"), "emitter.enabled", 0);
    node.setNum(scene.find("Fire"), "light.intensity", 0);
    node.setNum(scene.find("Sparks"), "emitter.enabled", 0);
}
"""

FILM = """
size 160x90
fps 10
scene scenes/fire.daidalos
effects quality=low
shot burning 0 0.6
  cam.eye 0,1.5,5
  cam.target 0,0.8,0
  Fire.emitter.enabled 1 0.3:0 ease=hold
"""

SHOT = dict(eye=[0, 1.5, 5], target=[0, 0.8, 0], width=160, height=90, effects="quality=low")


def build(dai, project, scene):
    dai.ok("project.create", path=project)
    dai.ok("scene.create", **scene)
    dai.ok("scene.add", name="World", kind="empty", props={"environment": "sky=0,0,0 ground=0,0,0 ambient=0 fog=0 fog_color=0,0,0"}, **scene)
    dai.ok("scene.add", name="Floor", size=[12, 0.2, 12], position=[0, -0.1, 0], motion="static", color=[0.6, 0.6, 0.6], **scene)
    for kind in ("fire", "smoke", "sparks"):
        dai.ok("scene.add", name=kind.capitalize(), kind=kind, size=[0.8, 0, 0.8], position=[0, 0.05, 0], **scene)


def film_pictures(dai, project, out, samples):
    dai.ok("film.render", project=project, film="fire.film", out=out, samples=samples)
    return [open(os.path.join(out, "f0000%d.png" % i), "rb").read() for i in range(6)]


def fire_checks(dai, check, tmp, mean_colour):
    project, out = os.path.join(tmp, "Fire"), os.path.join(tmp, "fire-out")
    os.makedirs(out, exist_ok=True)
    scene = dict(project=project, scene="scenes/fire.daidalos")
    build(dai, project, scene)

    def shot(name, ticks=1):
        path = os.path.join(out, name + ".png")
        dai.ok("render.shot", out=path, ticks=ticks, **SHOT, **scene)
        return path

    first = shot("burning")
    r, g, b = mean_colour(first)
    check(r > 12 and r > 1.5 * b, "a fire lights the night, warm from the first picture on: %.0f %.0f %.0f" % (r, g, b))

    fire = dai.ok("scene.inspect", name="Fire", detail=True, **scene)["nodes"][0]
    check(fire["kind"] == "emitter" and fire["props"]["emitter.look"] == "flame", "inspect names an emitter and its look")
    dai.error("E_BAD_PARAM", "scene.set", node="Fire", props={"emitter.colour": 1}, **scene)

    with open(os.path.join(project, "fire.film"), "w") as f:
        f.write(FILM)
    pictures = film_pictures(dai, project, os.path.join(out, "film"), 3)
    check(pictures == film_pictures(dai, project, os.path.join(out, "film2"), 3), "a film of a fire comes out the same twice")
    burning, gone = (mean_colour(os.path.join(out, "film", "f0000%d.png" % i))[0] for i in (2, 5))
    check(gone < 0.8 * burning, "a film puts the fire out: %.0f to %.0f" % (burning, gone))

    dai.ok("script.write", path="out.js", source=OUT_JS, attach="Floor", **scene)
    dark = mean_colour(shot("out", ticks=150))[0]
    check(dark < 0.3 * r, "a script puts the fire out: %.0f of %.0f" % (dark, r))

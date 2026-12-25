"""An area lamp set by every way there is: command line, script and film file.
The room is dark but for it, so each change has to show in the picture."""
import os

RED_JS = """function frame() {
    var lamp = scene.find("Softbox").light;
    lamp.color = {x: 1, y: 0, z: 0}; lamp.width = 4;
}
"""

FILM = """
size 160x90
fps 10
scene scenes/lamp.daidalos
effects quality=low
shot colours 0 0.2
  cam.eye 0,3,6
  cam.target 0,0,0
  Softbox.light.width 0.5 0.1:4 ease=hold
  Softbox.light.color 1,0,0 0.1:0,0,1 ease=hold
"""


def build(dai, project, scene):
    dai.ok("project.create", path=project)
    dai.ok("scene.create", **scene)
    dai.ok("scene.add", name="World", kind="empty", props={"environment": "sky=0,0,0 ground=0,0,0 ambient=0 fog=0 fog_color=0,0,0"}, **scene)
    dai.ok("scene.add", name="Floor", size=[8, 0.2, 8], position=[0, -0.1, 0], motion="static", color=[0.6, 0.6, 0.6], **scene)
    dai.ok("scene.add", name="Softbox", kind="light", light="area", size=[2, 1, 0], position=[0, 2.5, 0], look_at=[0, 0, 0.1],
           intensity=3, range=10, **scene)


def area_lamp_checks(dai, check, tmp, mean_colour):
    project, out = os.path.join(tmp, "AreaLamp"), os.path.join(tmp, "area-lamp-out")
    os.makedirs(out, exist_ok=True)
    scene = dict(project=project, scene="scenes/lamp.daidalos")
    build(dai, project, scene)

    def shot(name):
        path = os.path.join(out, name + ".png")
        dai.ok("render.shot", out=path, eye=[0, 3, 6], target=[0, 0, 0], width=160, height=90, effects="quality=low",
               **scene)
        return sum(mean_colour(path))

    lit = shot("lit")
    dai.ok("scene.set", node="Softbox", props={"light.intensity": 0.001}, **scene)
    check(lit > shot("dark") + 20, "an area lamp from the command line lights the floor: %.0f" % lit)
    dai.ok("scene.set", node="Softbox", props={"light.intensity": 3}, **scene)

    dai.ok("light.bake", samples=16, density=2, **scene)
    dai.ok("scene.set", node="Softbox", props={"light.width": 3}, **scene)
    check(dai.ok("light.status", **scene)["state"] == "stale", "a wider lamp makes the baked light stale")

    with open(os.path.join(project, "lamp.film"), "w") as f:
        f.write(FILM)
    dai.ok("film.render", project=project, film="lamp.film", out=os.path.join(out, "film"), samples=1)
    red, blue = (mean_colour(os.path.join(out, "film", "f0000%d.png" % i)) for i in (0, 1))
    check(red[0] > red[2] + 10 and blue[2] > blue[0] + 10, "a film turns the lamp from red to blue: %s %s" % (red, blue))

    dai.ok("script.write", path="red.js", source=RED_JS, attach="Floor", **scene)
    path = os.path.join(out, "script.png")
    dai.ok("render.shot", out=path, eye=[0, 3, 6], target=[0, 0, 0], width=160, height=90, ticks=3, **scene)
    r, g, b = mean_colour(path)
    check(r > b + 10, "a script turns the lamp red: %.0f %.0f %.0f" % (r, g, b))

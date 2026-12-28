"""Screens that show the scene live: what is on them, how often their pictures are
taken and by whom, in the game and in a film (docs/SCREENS.md)."""
import os

SIGN_JS = """function frame() {
    ui.show(ui.box({ id: "sign", width: "100%", height: "100%", background: "#00ff00" }), { screen: "Sign" });
}
"""

FILM = """
size 160x90
fps 10
scene scenes/tv.daidalos
effects quality=low
shot tv 0 0.4
  cam.eye 0,1,5
  cam.target 0,1,0
  Television.screen.brightness 1 0.2:0 ease=hold
"""

SHOT = dict(eye=[0, 1, 5], target=[0, 1, 0], width=160, height=90, effects="quality=low")
SCREEN = dict(kind="box", size=[1.6, 1.2, 0.1], motion="static")


def screen(source="", fps=0, **more):
    props = {"screen.enabled": 1, "screen.source": source, "screen.fps": fps, "screen.width": 160, "screen.height": 120}
    props.update({"screen." + name: value for name, value in more.items()})
    return props


def build(dai, project, scene):
    dai.ok("project.create", path=project)
    dai.ok("scene.create", **scene)
    dai.ok("scene.add", name="World", kind="empty", props={"environment": "sky=0,0,0 ground=0,0,0 ambient=0 fog=0 fog_color=0,0,0"}, **scene)
    # far from the camera of the picture, so only a screen can bring its red there
    dai.ok("scene.add", name="Wall", size=[8, 8, 0.2], position=[100, 0, -3], motion="static", color=[0.9, 0.05, 0.05], **scene)
    dai.ok("scene.add", name="Lamp", kind="light", position=[100, 0, 1], intensity=20, range=20, **scene)
    dai.ok("scene.add", name="Camera", kind="camera", position=[0, 1, 5], look_at=[0, 1, 0], **scene)
    dai.ok("scene.add", name="Eye", kind="camera", position=[100, 0, 0], look_at=[100, 0, -3], **scene)
    dai.ok("scene.add", name="Television", position=[0, 1, 0], props=screen("Eye"), **SCREEN, **scene)


def screen_checks(dai, check, tmp, png_samples):
    project, out = os.path.join(tmp, "Screens"), os.path.join(tmp, "screens-out")
    os.makedirs(out, exist_ok=True)
    scene = dict(project=project, scene="scenes/tv.daidalos")
    build(dai, project, scene)

    def middle(path):
        pixels = png_samples(path)[2]
        return tuple(pixels[len(pixels) // 2])       # 23 rows of 40

    def shot(name, **view):
        path = os.path.join(out, name + ".png")
        dai.ok("render.shot", out=path, **dict(SHOT, **view), **scene)
        return middle(path)

    def taken(ticks=30):
        return dai.ok("perf", ticks=ticks, width=160, height=90, effects="quality=low", **scene)["screen_pictures"]

    red = shot("camera")
    check(red[0] > 80 and red[0] > 3 * red[2], "a television shows what its camera sees: %s" % (red,))
    check(taken() == 30, "one picture per tick: %s" % taken())
    dai.ok("scene.add", name="Copy", position=[1.7, 1, 0], props=screen("Eye"), **SCREEN, **scene)
    check(taken() == 30, "two screens with one source share it: %s" % taken())
    dai.ok("scene.set", node="Copy", props={"screen.source": "Camera"}, **scene)
    check(taken() == 60, "another source is another picture: %s" % taken())
    dai.ok("scene.set", node="Copy", props={"transform.position": [30, 1, 0]}, **scene)
    check(taken() == 30, "a screen out of sight costs nothing: %s" % taken())
    dai.ok("scene.add", name="Curtain", kind="box", size=[4, 4, 0.1], position=[0, 1, 1], motion="static", **scene)
    check(taken() <= 3, "a screen behind a wall is given up after a frame or two: %s" % taken())
    dai.ok("scene.set", node="Curtain", props={"transform.position": [2.2, 1, 1]}, **scene)
    check(taken() == 30, "one that is half behind a wall is not: %s" % taken())
    dai.ok("scene.remove", node="Curtain", **scene)
    dai.ok("scene.set", node="Television", props={"screen.fps": 10}, **scene)
    check(4 <= taken() <= 6, "half a second at 10 pictures per second: %s" % taken())

    dai.ok("scene.set", node="Television", props={"screen.source": "Wall", "screen.background": [0, 0, 1]}, **scene)
    wall = shot("thing")
    check(wall[0] > 60 and wall[0] > 3 * wall[2], "a thing alone fills the screen: %s" % (wall,))
    dai.ok("scene.set", node="Television", props={"screen.source": ""}, **scene)
    empty = shot("empty")
    check(empty[2] > 150 and empty[0] < 30, "without a source its background: %s" % (empty,))

    dai.ok("scene.set", node="Television", props={"screen.source": "Eye"}, **scene)
    with open(os.path.join(project, "tv.film"), "w") as f:
        f.write(FILM)
    dai.ok("film.render", project=project, film="tv.film", out=os.path.join(out, "film"), samples=2)
    on, off = (middle(os.path.join(out, "film", "f0000%d.png" % i)) for i in (1, 3))
    check(on[0] > 80 and off[0] < 15, "a film shows the screen and switches it off: %s %s" % (on, off))

    dai.ok("scene.set", node="Television", name="Sign", props={"screen.source": ""}, **scene)
    dai.ok("script.write", path="sign.js", source=SIGN_JS, attach="Wall", **scene)
    sign = shot("sign", ticks=2)
    check(sign[1] > 150 and sign[0] < 30, "a script draws on a screen: %s" % (sign,))

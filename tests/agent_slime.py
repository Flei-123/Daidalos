"""Slime on a pump that a script runs: it creeps with the time of the game, stands when the
pump is off, fills to a level, and the same run gives the same picture."""
import os

PUMP_JS = """let running = %d;
function frame() {
    kit.slime(scene.find("Mass"), { on: running === 1, speed: 0.3, inertia: 0.1, level: 0.9, rise: 0.4 });
    var level = node.getNum(scene.find("Mass"), "slime.level"), moved = node.getNum(scene.find("Mass"), "slime.travel");
    node.setPos(scene.find("Gauge"), level, moved, 0);
}
"""

# Between two ticks of a film the mass is made anew for each picture.
FILM = """
size 64x64
fps 10
scene scenes/pump.daidalos
effects look=plain quality=low
shot creeps 0 0.3 warmup=0.2
  cam.eye 0,0.5,1
  cam.target 0,0.5,0
  cam.fov 20
"""

SHOT = dict(eye=[0, 1, 3], target=[0, 0.8, 0], width=160, height=120, effects="quality=low")


def build(dai, project, scene):
    dai.ok("project.create", path=project)
    dai.ok("scene.create", **scene)
    dai.ok("scene.add", name="Floor", size=[6, 0.2, 6], position=[0, -0.1, 0], motion="static", **scene)
    dai.ok("scene.add", name="Gauge", kind="empty", **scene)
    dai.ok("scene.add", name="Mass", kind="slime", size=[0.6, 1.6, 0.6], position=[0, 0, 0],
           props={"slime.level": 0.2, "slime.color": [0.7, 0.05, 0.05]}, **scene)


def slime_checks(dai, check, tmp, mean_colour):
    project, out = os.path.join(tmp, "Slime"), os.path.join(tmp, "slime-out")
    os.makedirs(out, exist_ok=True)
    scene = dict(project=project, scene="scenes/pump.daidalos")
    build(dai, project, scene)

    def shot(name, ticks):
        path = os.path.join(out, name + ".png")
        dai.ok("render.shot", out=path, ticks=ticks, **SHOT, **scene)
        with open(path, "rb") as f:
            return f.read()

    def pump(running):
        dai.ok("script.write", path="pump.js", source=PUMP_JS % running, attach="Floor", **scene)

    def pumped(ticks):
        dai.ok("sim.start", **scene)
        dai.ok("sim.step", ticks=ticks)
        level, moved, _ = dai.ok("state.query", nodes=["Gauge"])["nodes"][0]["pos"]
        dai.ok("sim.stop")
        return level, moved

    mass = dai.ok("scene.inspect", name="Mass", detail=True, **scene)["nodes"][0]
    check(mass["kind"] == "slime", "inspect names slime: %s" % mass["kind"])
    dai.error("E_BAD_PARAM", "scene.set", node="Mass", props={"slime.heigth": 1}, **scene)

    pump(0)
    level, moved = pumped(60)
    check(abs(level - 0.2) < 1e-4 and moved == 0, "with the pump off it stands: level %.3f, moved %.3f" % (level, moved))
    low = shot("off", 60)

    pump(1)
    level, moved = pumped(60)
    check(0.5 < level < 0.65 and 0.2 < moved < 0.32, "a second of pumping: level %.3f, moved %.3f" % (level, moved))
    risen = shot("on", 60)
    check(risen != low, "the picture shows it risen")
    pump(1)     # a changed scene starts over, otherwise the next picture goes on from here
    check(risen == shot("again", 60), "the same run gives the same picture")

    def looks(name, **props):
        dai.ok("scene.set", node="Mass", props={"slime." + key: value for key, value in props.items()}, **scene)
        path = os.path.join(out, name + ".png")
        dai.ok("render.shot", out=path, ticks=60, eye=[0, 0.5, 1], target=[0, 0.5, 0], fov=20, width=64, height=64, effects="quality=low", **scene)
        return mean_colour(path)

    dai.ok("scene.add", name="Behind", size=[6, 4, 0.2], position=[0, 1, -2], motion="static", color=[0.8, 0.8, 0.8], **scene)
    tar = looks("tar", level=0.9, color=[0.006, 0.005, 0.0035])
    honey = looks("honey", color=[0.85, 0.42, 0.04], transparency=0.95)
    lava = looks("lava", color=[0.02, 0.015, 0.012], transparency=0, glow=[5, 0.7, 0.04], roughness=0.8)
    check(sum(honey) > sum(tar) + 60 and honey[0] > honey[2] + 40, "honey lets light through and is yellow: %s, tar %s" % (honey, tar))
    check(lava[0] > tar[0] + 60 and lava[0] > lava[2] + 40, "lava glows: %s" % (lava,))
    with open(os.path.join(project, "creeps.film"), "w") as f:
        f.write(FILM)
    dai.ok("film.render", project=project, film="creeps.film", out=os.path.join(out, "film"), samples=2)
    filmed = mean_colour(os.path.join(out, "film", "f00001.png"))
    check(filmed[0] > filmed[2] + 40, "a film shows the lava: %s" % (filmed,))

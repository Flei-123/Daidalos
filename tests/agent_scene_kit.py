"""The five scene building blocks as an agent uses them: touches (sound and effect
from one trigger), strings of lights, dirty ground, follow cameras and swarms."""
import math
import os

FILM = """
size 160x90
fps 10
scene scenes/kit.daidalos
effects quality=low
shot drop 0 1.2
  cam.follow Crate
  cam.move %s
"""

SHOT = dict(eye=[0, 3, 7], target=[0, 0.5, 0], width=160, height=90, effects="quality=low")
NIGHT = "sky=0,0,0 ground=0,0,0 ambient=0 fog=0 fog_color=0,0,0"


def new_scene(dai, project, name, environment):
    scene = dict(project=project, scene="scenes/%s.daidalos" % name)
    dai.ok("scene.create", **scene)
    dai.ok("scene.add", name="World", kind="empty", props={"environment": environment}, **scene)
    dai.ok("scene.add", name="Floor", size=[20, 0.2, 20], position=[0, -0.1, 0], motion="static",
           color=[0.6, 0.6, 0.6], **scene)
    return scene


def add_crate(dai, scene, name="Crate", height=2.0, **more):
    dai.ok("scene.add", name=name, size=[0.6, 0.6, 0.6], position=[0, height, 0], motion="dynamic", **more, **scene)


def events(dai, scene, ticks, kind):
    dai.ok("sim.start", **scene)
    dai.ok("sim.step", ticks=ticks, **scene)
    return dai.ok("state.events", kind=kind, limit=500, **scene)["events"]


def touch_checks(dai, check, project):
    scene = new_scene(dai, project, "kit", "ambient=1")
    add_crate(dai, scene, props={"touch.material": "metal"})
    touches = events(dai, scene, 90, "touch")
    check(touches and touches[0]["a"] == "touch_metal_hit", "a falling crate is a metal hit: %s" % touches[:1])
    sounds = [(e["tick"], e["a"]) for e in dai.ok("state.events", kind="audio", limit=500, **scene)["events"]
              if e["a"].startswith("touch_")]
    check(sounds == [(e["tick"], e["a"]) for e in touches], "every touch sound comes from a touch, and every touch sounds")
    dai.ok("sim.step", ticks=300, **scene)
    late = [e for e in dai.ok("state.events", kind="touch", limit=500, **scene)["events"] if e["tick"] > 150]
    check(not late, "a crate at rest stays silent: %d" % len(late))

    dai.ok("scene.set", node="World", props={"environment": "ambient=1 touch_sound=0 touch_effect=0"}, **scene)
    check(not events(dai, scene, 90, "touch"), "a scene can switch touches off")
    dai.ok("scene.set", node="World", props={"environment": "ambient=1"}, **scene)
    dai.ok("scene.set", node="Crate", props={"touch.sound": 0, "touch.effect": 0}, **scene)
    check(not events(dai, scene, 90, "touch"), "an object can switch its touches off")
    dai.ok("scene.set", node="Crate", props={"touch.sound": 1, "touch.effect": 1}, **scene)


def walking_checks(dai, check, project):
    scene = new_scene(dai, project, "walk", "ambient=1")
    add_crate(dai, scene, name="Walker", height=0.31)
    dai.ok("script.write", path="walker.js", source="function frame() { self.velocity = [2, 0, 0]; }\n",
           attach="Walker", **scene)
    scrapes = [e for e in events(dai, scene, 120, "touch") if not e["a"].endswith("_hit")]
    check(not scrapes, "a figure its script walks does not scrape: %d" % len(scrapes))


def film_sound_checks(dai, check, project, out):
    dai.ok("sound.build", project=project, name="touch_metal_hit", template="impact")
    folder = os.path.join(out, "heard")
    os.makedirs(folder, exist_ok=True)
    dai.ok("film.render", project=project, film="chase.film", out=folder, samples=1)
    wav = os.path.join(folder, "audio.wav")
    check(os.path.exists(wav) and any(open(wav, "rb").read()[44:]), "a film mixes the touches of its shots by itself")
    part = os.path.join(out, "heard_part")
    os.makedirs(part, exist_ok=True)
    dai.ok("film.render", project=project, film="chase.film", out=part, samples=1, **{"from": 0.5, "to": 0.7})
    whole, slice_ = (open(path, "rb").read()[44:] for path in (wav, os.path.join(part, "audio.wav")))
    begin = 24000 * 4                       # half a second of 48 kHz stereo at 16 bits
    check(slice_ and whole[begin:begin + len(slice_)] == slice_, "a part of a film sounds like the same seconds of the whole")


def lights_checks(dai, check, project, out, mean_colour):
    scene = new_scene(dai, project, "lights", NIGHT)
    dai.ok("scene.add", name="Garland", kind="lights",
           props={"lights.points": "-4,2,0 0,2,0 4,2,0", "lights.spacing": 0.25, "lights.size": 0.1}, **scene)

    def shot(name):
        path = os.path.join(out, name + ".png")
        dai.ok("render.shot", out=path, **SHOT, **scene)
        return path

    r, g, b = mean_colour(shot("lit"))
    check(r > 3 and r > 1.4 * b, "a string of lights lights a night warm: %.1f %.1f %.1f" % (r, g, b))
    dai.ok("scene.set", node="Garland", props={"lights.broken": 1.0}, **scene)
    check(mean_colour(shot("broken"))[0] < 0.5 * r, "broken bulbs stay dark")


def dirt_checks(dai, check, project, out):
    scene = new_scene(dai, project, "dirt", "ambient=1")

    def shot(name):
        path = os.path.join(out, name + ".png")
        dai.ok("render.shot", out=path, **SHOT, **scene)
        return open(path, "rb").read()

    clean = shot("clean")
    dai.ok("scene.add", name="Road", kind="dirt",
           props={"dirt.points": "-5,0 5,0", "dirt.width": 4, "dirt.snow": 0.5}, **scene)
    dirty = shot("dirty")
    check(dirty != clean, "dirt on a way shows")
    check(dirty == shot("dirty-again"), "the same dirt every time")


def camera_checks(dai, check, project, out, mean_colour):
    for move in ("chase", "low", "flyby", "impact"):
        with open(os.path.join(project, move + ".film"), "w") as f:
            f.write(FILM % move)

    def pictures(move, folder, **part):
        path = os.path.join(out, folder)
        os.makedirs(path, exist_ok=True)
        dai.ok("film.render", project=project, film=move + ".film", out=path, samples=1, **part)
        return [open(os.path.join(path, n), "rb").read() for n in sorted(os.listdir(path)) if n.endswith(".png")]

    whole = pictures("chase", "chase")
    check(len(whole) == 12, "a follow camera renders its shot: %d" % len(whole))
    jumped = pictures("chase", "jumped", **{"from": 0.8})
    check(jumped == whole[8:], "jumping into a follow shot gives the pictures playing gives")
    for move in ("low", "flyby", "impact"):
        check(pictures(move, move) != whole, "%s is a camera of its own" % move)


def swarm_checks(dai, check, project):
    scene = new_scene(dai, project, "swarm", "ambient=1")
    dai.ok("scene.add", name="Goal", kind="empty", position=[0, 0, 6], **scene)
    dai.ok("scene.add", name="Crowd", kind="swarm", position=[0, 0, -4], size=[6, 0, 3],
           props={"swarm.count": 12, "swarm.target": "Goal", "swarm.speed": 2.0, "swarm.stop": 2.0}, **scene)

    def walkers(ticks):
        dai.ok("sim.start", **scene)
        dai.ok("sim.step", ticks=ticks, **scene)
        return dai.ok("state.query", nodes=["Crowd"], detail=True, **scene)["nodes"][0]["walkers"]

    def mean_far(all_):
        return sum(math.dist((p[0], p[2]), (0, 6)) for p in all_) / len(all_)

    first, later = walkers(2), walkers(420)
    check(len(later) == 12 and mean_far(later) < mean_far(first) - 4, "a swarm walks to its goal")
    closest = min(math.dist(a, b) for i, a in enumerate(later) for b in later[i + 1:])
    check(closest > 0.55, "walkers do not walk into each other: %.2f" % closest)
    check(later == walkers(420), "the same walk every time")


def scene_kit_checks(dai, check, tmp, mean_colour):
    project, out = os.path.join(tmp, "SceneKit"), os.path.join(tmp, "scene-kit-out")
    os.makedirs(out, exist_ok=True)
    dai.ok("project.create", path=project)
    touch_checks(dai, check, project)
    walking_checks(dai, check, project)
    camera_checks(dai, check, project, out, mean_colour)
    film_sound_checks(dai, check, project, out)
    lights_checks(dai, check, project, out, mean_colour)
    dirt_checks(dai, check, project, out)
    swarm_checks(dai, check, project)

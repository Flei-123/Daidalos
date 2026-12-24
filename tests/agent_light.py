"""Baked light, driven through build/dai: made once, kept while nothing changes,
seen in the picture and by something that moves."""
import os


def build_room(dai, project):
    """A closed box with a red wall and one lamp: any light in the shade is bounced."""
    dai.ok("project.create", path=project)
    def add(name, size, position, color, **more):
        dai.ok("scene.add", project=project, name=name, size=size, position=position, color=color,
               motion=more.pop("motion", "static"), **more)
    white, red = [0.8, 0.8, 0.8], [0.8, 0.05, 0.05]
    add("Floor", [4, 0.2, 4], [0, -0.1, 0], white)
    add("Ceiling", [4, 0.2, 4], [0, 2.6, 0], white)
    add("Red", [0.2, 2.5, 4], [-2.1, 1.25, 0], red)
    add("Right", [0.2, 2.5, 4], [2.1, 1.25, 0], white)
    add("Back", [4, 2.5, 0.2], [0, 1.25, -2.1], white)
    add("Front", [4, 2.5, 0.2], [0, 1.25, 2.1], white)
    add("Walker", [0.4, 1.2, 0.4], [-1.2, 0.6, -1.2], white, motion="kinematic")
    dai.ok("scene.add", project=project, name="Lamp", kind="light", position=[0.8, 2.2, 0], intensity=3, range=8,
           props={"light.bake": 1})
    dai.ok("scene.add", project=project, name="World", kind="empty",
           props={"environment": "sky=0,0,0 ground=0,0,0 ambient=0 fog=0 exposure=0.3"})


def shot(dai, project, out, eye, target):
    dai.ok("render.shot", project=project, out=out, eye=eye, target=target, width=160, height=120)
    return out


def light_checks(dai, check, out_dir, mean_colour):
    project = os.path.join(out_dir, "Baked")
    build_room(dai, project)
    cheap = dict(project=project, samples=64, bounces=3, density=6)
    corner = dict(eye=[0.5, 1.4, 0.5], target=[-1.2, 0.7, -1.2])
    dark = shot(dai, project, os.path.join(out_dir, "dark.png"), **corner)

    check(dai.ok("light.status", project=project)["state"] == "missing", "no light before the first bake")
    first = dai.ok("light.bake", **cheap)
    check(first["baked"] and first["pieces"] == 6 and first["probes"] > 0, "light.bake: %s" % first)
    with open(first["light"], "rb") as f:
        one = f.read()
    check(dai.ok("light.bake", project=project)["baked"] is False, "nothing changed, nothing to bake")
    check(dai.ok("light.status", project=project)["state"] == "fresh", "fresh with the settings of the bake")
    dai.ok("light.bake", project=project, force=True)
    with open(first["light"], "rb") as f:
        check(f.read() == one, "the same scene gives the same bytes")

    lit = shot(dai, project, os.path.join(out_dir, "lit.png"), **corner)
    r, g, b = mean_colour(lit)
    check(r + g + b > sum(mean_colour(dark)) * 1.1, "bounced light brightens the corner")
    check(r > b * 1.1, "the red wall colours the light: %.0f %.0f %.0f" % (r, g, b))

    dai.ok("scene.set", project=project, node="Red", color=[0.05, 0.05, 0.8])
    check(dai.ok("light.status", project=project)["state"] == "stale", "a new colour makes the light stale")
    check(dai.ok("light.bake", project=project)["baked"], "and it is baked again")
    dai.error("E_BAD_PARAM", "light.bake", project=project, density=0)
    dai.error("E_BAD_PARAM", "scene.set", project=project, node="World", props={"environment": "sky=blue"})
    dai.error("E_BAD_PARAM", "scene.create", project=project, scene="scenes/main.daidalos")

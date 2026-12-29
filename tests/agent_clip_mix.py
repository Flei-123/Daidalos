"""Clips fade into each other and share a body, in the game and in a film."""
import os

VIEW = dict(eye=[0, 1.2, 4], target=[0, 1, 0], width=240, height=240)
SWITCH = 0.5    # s of play before the script asks for the second clip
FILM = """size 240x240
fps 30
scene scenes/main.daidalos
shot one 0 2
  cam.eye 0,1.2,4
  cam.target 0,1,0
  Guy.anim 0:walk 1:cheer
%s"""


def contents(path):
    with open(path, "rb") as handle:
        return handle.read()


def stage(dai, figure, out_dir):
    """A project with one figure that knows `walk` and `cheer`."""
    project = os.path.join(out_dir, "Mixer")
    dai.ok("project.create", path=project)
    os.makedirs(os.path.join(project, "assets"), exist_ok=True)
    dai.ok("motion.apply", model=figure, clips=["walk", "cheer"], out=os.path.join(project, "assets", "guy.glb"))
    dai.ok("scene.add", project=project, name="Guy", position=[0, 0, 0],
           props={"node.asset": "guy.glb", "rigidbody.enabled": 0})
    return project


def played(dai, check, project, name, options, after=0.1):
    """The picture of the game `after` seconds past the change of clip."""
    source = ("var t = 0; function frame() { t += state.dt;"
              " kit.clip(self, t > %s ? 'cheer' : 'walk', %s); }" % (SWITCH, options))
    dai.ok("script.write", project=project, path="guy.js", source=source, attach="Guy")
    path = os.path.join(project, name + ".png")
    dai.ok("render.shot", project=project, out=path, ticks=int((SWITCH + after) * 60), **VIEW)
    return contents(path)


def filmed(dai, check, project, name, extra, at):
    with open(os.path.join(project, name + ".film"), "w") as handle:
        handle.write(FILM % extra)
    folder = os.path.join(project, name)
    dai.ok("film.render", project=project, film=name + ".film", out=folder, samples=1, **{"from": at, "to": at + 0.03})
    frames = sorted(f for f in os.listdir(folder) if f.endswith(".png"))
    check(bool(frames), "the film %s has a picture" % name)
    return contents(os.path.join(folder, frames[0])) if frames else b""


def clip_mix_checks(dai, check, figure, out_dir):
    project = stage(dai, figure, out_dir)
    faded = played(dai, check, project, "faded", "{}")
    cut = played(dai, check, project, "cut", "{fade: 0}")
    check(faded != cut, "kit.clip fades: 0.1 s after the change it is not yet the new clip")
    upper = played(dai, check, project, "upper", "{fade: 0, upper: 'walk'}")
    check(upper != cut, "kit.clip takes the upper body from the second clip")
    check(filmed(dai, check, project, "soft", "", 1.1) != filmed(dai, check, project, "hard", "  Guy.anim_fade 0\n", 1.1),
          "a new word on <node>.anim fades in")
    check(filmed(dai, check, project, "late", "", 1.6) == filmed(dai, check, project, "late_hard", "  Guy.anim_fade 0\n", 1.6),
          "after the fade only the new clip is left")
    both = filmed(dai, check, project, "both", "  Guy.anim_upper cheer\n", 0.5)
    check(both != filmed(dai, check, project, "plain", "", 0.5), "anim_upper raises the arms of a walk")
    with open(os.path.join(project, "wrong.film"), "w") as handle:
        handle.write(FILM % "  Guy.anim_upper nothing\n")
    dai.error("E_RENDER", "film.render", project=project, film="wrong.film", out=os.path.join(project, "wrong"))

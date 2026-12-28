"""Flat mirrors (docs/MIRRORS.md): the scene from the other side of the glass, live, at any
quality, with what the player's camera does not see of itself."""
import json
import os

from agent_models import FLAPPER

VIEW = dict(eye=[0, 1, 3], target=[0, 1, 0], width=320, height=180, effects="quality=low")
MIRROR = {"screen.enabled": 1, "screen.mirror": 1, "screen.height": 256}
RECIPE = '{"name": "pane", "materials": {"frame": {"color": [0, 0, 0]}, "glass": {"gradient": [[1, 1, 1], [1, 1, 1]]}}, ' \
         '"bake": {"size": 64, "ao_rays": 0}, "parts": [' \
         '{"name": "frame", "material": "frame", "shape": {"type": "box", "size": [2.2, 1.7, 0.02], "at": [0, 0, -0.03]}}, ' \
         '{"name": "glass", "material": "glass", "shape": {"type": "box", "size": [2, 1.5, 0.02]}}]}'


def build(dai, project, scene):
    dai.ok("project.create", path=project)
    dai.ok("scene.create", **scene)
    dai.ok("scene.add", name="World", kind="empty", props={"environment": "sky=1,1,1 ground=1,1,1 ambient=1.5 fog=0"}, **scene)
    dai.ok("scene.add", name="Glass", kind="box", size=[2, 1.5, 0.02], position=[0, 1, 0], motion="static", props=MIRROR, **scene)
    # behind the camera: red on the left of who looks into the mirror, green on the right
    for name, x, color in (("Red", -1.2, [0.9, 0.02, 0.02]), ("Green", 1.2, [0.02, 0.8, 0.02])):
        dai.ok("scene.add", name=name, kind="box", size=[1.2, 1.2, 0.1], position=[x, 1, 4], motion="static", color=color, **scene)
    # and one behind the glass, which must not get in
    dai.ok("scene.add", name="Behind", kind="box", size=[6, 6, 0.1], position=[0, 1, -1], motion="static", color=[0, 0, 0.9], **scene)


def is_red(c): return c[0] > 60 and c[0] > 2 * c[1] and c[0] > 2 * c[2]
def is_green(c): return c[1] > 60 and c[1] > 2 * c[0] and c[1] > 2 * c[2]


def mirror_checks(dai, check, tmp, png_samples):
    project, out = os.path.join(tmp, "Mirrors"), os.path.join(tmp, "mirrors-out")
    os.makedirs(out, exist_ok=True)
    scene = dict(project=project, scene="scenes/bath.daidalos")
    build(dai, project, scene)

    def shot(name, **view):
        path = os.path.join(out, name + ".png")
        dai.ok("render.shot", out=path, **dict(VIEW, **view), **scene)
        width, height, pixels = png_samples(path)
        columns = (width + 3) // 4
        row = pixels[((height + 3) // 4) // 2 * columns:][:columns]
        return lambda share: row[int(share * (columns - 1))]        # along the middle of the picture

    def both_sides(at, what):
        left, right = at(0.39), at(0.61)
        check(is_red(left) and is_green(right), "%s: left %s, right %s" % (what, left, right))

    both_sides(shot("front"), "what is behind the camera, not turned round")
    both_sides(shot("again", effects="quality=high"), "the same at high quality")
    between = shot("between")(0.5)
    check(between[0] > 60, "the sky between the two and nothing from behind the glass: %s" % (between,))
    # from the right one sees what stands on the left
    aside = shot("aside", eye=[0.6, 1, 2])(0.5)
    check(is_red(aside), "from the right the red one: %s" % (aside,))

    # a body in first person: in the mirror, not before the eyes
    dai.ok("scene.add", name="Body", kind="box", size=[0.5, 0.5, 0.5], position=[0, 1, 2], motion="static", color=[0.9, 0.9, 0.02],
           props={"renderer.unseenByPlayer": 1}, **scene)
    seen = shot("body")(0.5)
    check(min(seen[0], seen[1]) > 60 and seen[2] < 60, "the body is in the mirror and does not hide it: %s" % (seen,))
    straight = shot("no-body", eye=[0, 1, 4.5], target=[0, 1, 9])(0.5)
    dai.ok("scene.set", node="Body", props={"transform.position": [0, 1, 7]}, **scene)
    check(shot("no-body-2", eye=[0, 1, 4.5], target=[0, 1, 9])(0.5) == straight, "the camera looks at it and sees nothing")
    dai.ok("scene.set", node="Body", props={"transform.position": [0, 1, 40]}, **scene)

    # the same for one that moves its limbs
    with open(os.path.join(project, "flapper.json"), "w") as f:
        json.dump(FLAPPER, f)
    dai.ok("model.build", recipe=os.path.join(project, "flapper.json"), out=os.path.join(project, "assets", "flapper.glb"))
    dai.ok("scene.add", name="Flapper", size=[1, 1, 1], position=[0, 0.4, 7],
           props={"node.asset": "flapper.glb", "rigidbody.enabled": 0}, **scene)
    dai.ok("script.write", path="flap.js", source='function frame() { kit.clip(self, "flap"); }', attach="Flapper", **scene)
    away = dict(eye=[0, 1, 4.5], target=[0, 1, 9], ticks=3)
    check(shot("limbs", **away)(0.5) != straight, "a moving model stands there")
    dai.ok("scene.set", node="Flapper", props={"renderer.unseenByPlayer": 1}, **scene)
    check(shot("no-limbs", **away)(0.5) == straight, "a moving model is left out as well")
    dai.ok("scene.remove", node="Flapper", **scene)

    # the glass of a model, found by its material whatever its picture coordinates are
    with open(os.path.join(project, "pane.json"), "w") as f:
        f.write(RECIPE)
    dai.ok("model.build", recipe=os.path.join(project, "pane.json"), out=os.path.join(project, "assets", "pane.glb"))
    dai.ok("scene.remove", node="Glass", **scene)
    dai.ok("scene.add", name="Pane", size=[1, 1, 1], position=[0, 1, 0],
           props=dict(MIRROR, **{"node.asset": "pane.glb", "screen.material": "glass", "rigidbody.enabled": 0}), **scene)
    both_sides(shot("model"), "the glass of a model")

    pictures = dai.ok("perf", ticks=10, width=160, height=90, effects="quality=low", **scene)["screen_pictures"]
    check(pictures == 0, "a mirror nobody looks at costs nothing: %s" % pictures)
    dai.ok("scene.add", name="Camera", kind="camera", position=[0, 1, 3], look_at=[0, 1, 0], **scene)
    pictures = dai.ok("perf", ticks=10, width=160, height=90, effects="quality=low", **scene)["screen_pictures"]
    check(pictures == 10, "one picture for every picture of the game: %s" % pictures)

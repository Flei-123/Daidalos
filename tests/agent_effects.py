"""A game's own particle shader (assets/shaders, emitter.look): built from the command line,
refused with the compiler's line, drawn in the picture, and the chain reaction example that
rests on it. Part of tests/test_agent.py.
"""
import os
import subprocess
import sys

EXAMPLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples", "fireball")

GREEN_BALL = """vec4 effect(Effect e) {
    return dot(e.place, e.place) < 1.0 ? vec4(0.0, 1.0, 0.0, 1.0) : vec4(0.0);
}
"""
BALL = {"emitter.look": "green_ball", "emitter.rate": 0, "emitter.burst": 1, "emitter.life": 30,
        "emitter.lifeJitter": 0, "emitter.speed": 0, "emitter.gravity": 0, "emitter.turbulence": 0,
        "emitter.sizeStart": 2, "emitter.sizeEnd": 2, "emitter.alphaStart": 1, "emitter.alphaEnd": 1,
        "emitter.fadeIn": 0, "emitter.warmup": 0}


def green_picture(dai, project, out, mean_colour):
    scene = dict(project=project, scene="scenes/ball.daidalos")
    dai.ok("scene.create", **scene)
    dai.ok("scene.add", name="World", kind="empty",
           props={"environment": "sky=0,0,0 ground=0,0,0 ambient=0 fog=0 fog_color=0,0,0"}, **scene)
    dai.ok("scene.add", name="Ball", kind="fire", size=[0.1, 0.1, 0.1], position=[0, 1, 0], props=BALL, **scene)
    path = os.path.join(out, "ball.png")
    dai.ok("render.shot", out=path, ticks=4, eye=[0, 1, 4], target=[0, 1, 0], width=160, height=90,
           effects="quality=low", **scene)
    return mean_colour(path)


def effect_checks(dai, check, tmp, mean_colour):
    project = os.path.join(tmp, "Effects")
    dai.ok("project.create", path=project)
    folder = os.path.join(project, "assets", "shaders")
    os.makedirs(folder, exist_ok=True)
    source = os.path.join(folder, "green_ball.glsl")

    with open(source, "w") as f:
        f.write("vec4 effect(Effect e) {\n    return nonsense;\n}\n")
    refused = dai.raw("shader.build", project=project).get("error") or {}
    check(refused.get("code") == "E_CHECK_FAILED" and "green_ball.glsl:2:" in refused.get("message", "")
          and "nonsense" in refused.get("message", ""), "a broken shader is refused with its line: %s" % refused)

    with open(source, "w") as f:
        f.write(GREEN_BALL)
    built = dai.ok("shader.build", project=project)["built"]
    check(len(built) == 1 and os.path.exists(os.path.join(folder, "green_ball.spv")), "shader.build writes the .spv")

    r, g, b = green_picture(dai, project, tmp, mean_colour)
    check(g > 8 and g > 2 * r and g > 2 * b, "the game's shader draws its particle: %.0f %.0f %.0f" % (r, g, b))

    subprocess.run([sys.executable, os.path.join(EXAMPLE, "build.py")], check=True, stdout=subprocess.DEVNULL)
    yard = os.path.join(EXAMPLE, "project")
    dai.ok("sim.start", project=yard, scene="scenes/yard.daidalos")
    dai.ok("sim.step", ticks=600)
    left = dai.ok("script.eval", code="JSON.stringify(node.getNum(scene.find('Drum_08'), 'renderer.enabled'))")
    dai.ok("sim.stop")
    check(left["value"] in ("0", '"0"'), "the chain reaches the last drum: %s" % left)

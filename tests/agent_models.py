"""Building a model from a recipe, looking at it, and placing it in a scene."""
import json
import os
import shutil

FLAPPER = {
    "name": "flapper",
    "materials": {"skin": {"color": [0.2, 0.5, 0.2]}},
    "skeleton": [{"name": "root", "pos": [0, 0.6, 0], "radius": 0.3},
                 {"name": "arm_l", "parent": "root", "pos": [0.8, 0.8, 0], "radius": 0.1}],
    "parts": [{"name": "body", "material": "skin", "shape": {"type": "body", "cell": 0.05}}],
    "clips": [{"name": "flap", "duration": 1.0,
               "tracks": [{"joint": "arm_l", "wave": {"axis": [0, 0, 1], "degrees": 30, "period": 1}}]}],
    "bake": {"size": 64, "ao_rays": 0},
}


def placed_model(dai, check, out_dir, glb, png_samples):
    """A node names its model below assets/; one that cannot be read draws as a box."""
    project = os.path.join(out_dir, "placed")
    dai.ok("project.create", path=project)
    shutil.copy(glb, os.path.join(project, "assets", "flapper.glb"))
    pictures, told = [], []
    for asset in ("flapper.glb", "nobody.glb", "flapper.glb#wing"):
        scene, out = "scenes/%s.daidalos" % asset, os.path.join(out_dir, asset + ".png")
        dai.ok("scene.create", project=project, scene=scene)
        dai.ok("scene.add", project=project, scene=scene, name="Flapper", position=[0, 0, 0], motion="static",
               props={"node.asset": asset})
        shot = dai.ok("render.shot", project=project, scene=scene, out=out, eye=[0, 1, 4], target=[0, 0.7, 0],
                      width=96, height=72)
        pictures.append(png_samples(out)[2])
        told.append(json.dumps(shot["errors"]))
    check(pictures[0] != pictures[1], "a placed model is drawn, not its placeholder")
    check(told[0] == "[]" and "nobody.glb" in told[1], "a model that is not there is told: %s" % told)
    check("called 'wing', it has flapper" in told[2], "so is a wrong part, with the names there are: %s" % told[2])


def script_without_hook(dai, check, out_dir):
    """Nobody calls update(): the behaviour looks fine and never moves."""
    project = os.path.join(out_dir, "idle")
    dai.ok("project.create", path=project)
    with open(os.path.join(project, "assets", "idle.js"), "w") as f:
        f.write("function update() { node.setPos(self, 1, 0, 0); }\n")
    dai.ok("scene.add", project=project, name="Idle", kind="empty", position=[0, 0, 0], script="idle.js")
    dai.ok("sim.start", project=project)
    errors = json.dumps(dai.ok("state.errors")["errors"])
    dai.ok("sim.stop")
    check("idle.js" in errors and "frame()" in errors, "a script nothing calls is told: %s" % errors)


def painted_model(dai, check, out_dir, glb, mean_colour):
    """The material of a node covers its model, and a script can change it while the game runs."""
    project = os.path.join(out_dir, "painted")
    dai.ok("project.create", path=project)
    shutil.copy(glb, os.path.join(project, "assets", "flapper.glb"))
    for name, color in (("red", "1 0 0"), ("blue", "0 0 1")):
        with open(os.path.join(project, "assets", name + ".daimat"), "w") as f:
            f.write("daidalos-material 1\ncolor %s\n" % color)
    dai.ok("scene.add", project=project, name="Flapper", position=[0, 0, 0], motion="static",
           props={"node.asset": "flapper.glb", "material": "red.daimat"})
    dai.ok("sim.start", project=project)
    colours = []
    for name in ("red", "blue"):
        out = os.path.join(out_dir, "painted_%s.png" % name)
        dai.ok("script.eval", code="node.setStr(scene.find('Flapper'), 'material', '%s.daimat')" % name)
        dai.ok("render.shot", out=out, eye=[0, 0.6, 1.2], target=[0, 0.6, 0], width=96, height=72, ticks=2)
        colours.append(mean_colour(out))
    dai.ok("sim.stop")
    check(colours[0][0] > colours[0][2] and colours[1][2] > colours[1][0], "a node's material covers its model: %s" % colours)


def model_checks(dai, check, out_dir, png_samples, mean_colour):
    recipe = os.path.join(out_dir, "flapper.json")
    with open(recipe, "w") as f:
        json.dump(FLAPPER, f)
    glb = os.path.join(out_dir, "flapper.glb")
    built = dai.ok("model.build", recipe=recipe, out=glb)
    check(built.get("joints") == 3 and built.get("triangles", 0) > 0, "model.build reports: %s" % built)
    checked = dai.ok("model.check", model=glb)
    check('"clean": false' not in json.dumps(checked), "the built model is clean: %s" % checked)
    sheet = os.path.join(out_dir, "flapper.png")
    drawn = dai.raw("model.render", model=glb, out=sheet, width=96, height=72,
                    views=[[30, 12], [200, 18]], columns=2)
    if drawn["ok"]:
        width, height, pixels = png_samples(sheet)
        colours = len(set(pixels))
        check((width, height) == (192, 72) and colours > 4,
              "model.render draws the model: %dx%d, %d colours" % (width, height, colours))
        dai.ok("model.render", model=glb, out=sheet, width=96, height=72, clip="flap", frames=2)
        dai.error("E_NOT_FOUND", "model.render", model=glb, out=sheet, clip="walk")
        plain = dai.ok("model.render", model=glb, out=sheet, width=96, height=72)
        check(plain["texture_mb"] > 0 and "gpu_ms" in plain,
              "model.render says what the model costs: %.3f MB, %s ms" % (plain["texture_mb"], plain.get("gpu_ms")))
        before = open(sheet, "rb").read()
        dai.ok("model.render", model=glb, out=sheet, width=96, height=72, effects="quality=high")
        check(plain["triangles"] == built["triangles"] and open(sheet, "rb").read() != before,
              "effects change the picture of a model")
        dai.error("E_BAD_PARAM", "model.render", model=glb, out=sheet, effects="quality=lots")
        placed_model(dai, check, out_dir, glb, png_samples)
        script_without_hook(dai, check, out_dir)
        painted_model(dai, check, out_dir, glb, mean_colour)
    else:
        check(False, "model.render -> %s" % drawn.get("error"))
    with open(recipe, "w") as f:
        f.write("{}")
    dai.error("E_BAD_PARAM", "model.build", recipe=recipe, out=glb)


if __name__ == "__main__":
    import sys
    import tempfile

    import test_agent

    agent = test_agent.Dai()
    with tempfile.TemporaryDirectory() as folder:
        model_checks(agent, test_agent.check, folder, test_agent.png_samples, test_agent.mean_colour)
        agent.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

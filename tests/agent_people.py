"""People: what a recipe may say, and one whole person if the kit's downloads are here."""
import json
import os

PERSON = {"name": "extra",
          "human": {"age": 44, "gender": "male", "seed": 3, "hair": "short02", "beard": "full",
                    "clothes": ["overall_orange", "boots"]},
          "bake": {"size": 256, "ao_rays": 0}}


def built_twice(dai, check, out_dir, recipe):
    files = []
    for name in ("extra.glb", "extra_again.glb"):
        glb = os.path.join(out_dir, name)
        answer = dai.raw("model.build", recipe=recipe, out=glb)
        if not answer["ok"]:
            check("download" in json.dumps(answer).lower() or "fetch" in json.dumps(answer).lower(), "only the net may be missing: %s" % answer)
            return None
        files.append(open(glb, "rb").read())
    check(files[0] == files[1], "the same person twice is the same file")
    parts = {part["name"] for part in answer["data"]["parts"]}
    check({"body", "eyes", "teeth", "hair", "beard", "overall", "boots"} <= parts, "a person has all of it: %s" % sorted(parts))
    return glb


def face_in_a_scene(dai, check, out_dir, recipe, png_samples):
    project = os.path.join(out_dir, "people")
    dai.ok("project.create", path=project)
    dai.ok("model.build", recipe=recipe, out=os.path.join(project, "assets", "extra.glb"))
    listed = json.dumps(dai.ok("asset.licences", project=project))
    check("makehuman_core" in listed and "CC0-1.0" in listed, "a person in a project is in its licence list: %s" % listed)
    dai.ok("scene.add", project=project, name="Extra", position=[0, 0, 0], motion="static",
           props={"node.asset": "extra.glb", "face.life": 0})
    pictures = {}
    for name, props in (("calm", {}), ("jaw", {"face.jawOpen": 1}), ("happy", {"face.jawOpen": 0, "face.expression": "happy"})):
        if props:
            dai.ok("scene.set", project=project, node="Extra", props=props)
        out = os.path.join(out_dir, "face_%s.png" % name)
        dai.ok("render.shot", project=project, out=out, eye=[0, 1.68, 0.7], target=[0, 1.66, 0], width=160, height=160)
        pictures[name] = png_samples(out)[2]
    check(len(set(map(repr, pictures.values()))) == 3, "a face in a scene opens its mouth and smiles")


def people_checks(dai, check, out_dir, png_samples):
    options = dai.ok("human.options")
    check({"person", "face", "clothes", "hair", "expressions", "channels"} <= set(options), "human.options lists everything")
    check(len(options["channels"]) == 67, "52 channels of a face and 15 of speech")
    wrong = dai.raw("human.options", kind="cloths")
    check(not wrong["ok"] and "clothes" in wrong["error"]["message"], "a wrong name gets the right one back")
    recipe = os.path.join(out_dir, "extra.json")
    with open(recipe, "w") as f:
        json.dump(dict(PERSON, human=dict(PERSON["human"], face={"nose_with": 1})), f)
    wrong = dai.raw("model.build", recipe=recipe, out=os.path.join(out_dir, "wrong.glb"))
    check(not wrong["ok"] and "nose_width" in wrong["error"]["message"], "so does a wrong slider")
    with open(recipe, "w") as f:
        json.dump(PERSON, f)
    glb = built_twice(dai, check, out_dir, recipe)
    if glb:
        dai.ok("human.sheet", model=glb, out=os.path.join(out_dir, "sheet.png"), width=64, height=80)
        face_in_a_scene(dai, check, out_dir, recipe, png_samples)

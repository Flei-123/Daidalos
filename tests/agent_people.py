"""People: what a recipe may say, and one whole person if the kit's downloads are here."""
import json
import os
import struct

PERSON = {"name": "extra",
          "human": {"age": 44, "gender": "male", "seed": 3, "hair": "short02", "beard": "full",
                    "clothes": ["overall_orange", "boots"]},
          "clips": [{"name": "stand", "motion": "idle_neutral"}],
          "bake": {"size": 256, "ao_rays": 0}}


def hands_the_right_way(check, glb):
    """In the rest pose, for which every clip is written, the thumbs of hanging hands point ahead."""
    with open(glb, "rb") as f:
        data = f.read()
    nodes = json.loads(data[20:20 + struct.unpack_from("<I", data, 12)[0]])["nodes"]
    parent = {child: i for i, node in enumerate(nodes) for child in node.get("children", [])}

    def ahead(name):
        i, z = next(i for i, node in enumerate(nodes) if node.get("name") == name), 0
        while i is not None:
            z, i = z + nodes[i].get("translation", (0, 0, 0))[2], parent.get(i)
        return z
    for side in "lr":
        check(ahead("index1_" + side) > ahead("little1_" + side) + 0.03, "the index finger of hand %s is before the little one" % side)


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
    return project


# Placed by hand, a table in front of the legs: the face alone, close past the shoulder of somebody else, the
# same through the head of that one, then all of the body but the head.
HAND_SET = """size 160x90
fps 10
scene scenes/main.daidalos
shot face 0 0.5 subject=Extra
  Other.anim stand
  cam.eye 0,1.68,1.2
  cam.target 0,1.64,0
  cam.lens 85
shot behind 0.5 1 subject=Extra
  Other.anim stand
  cam.eye 0.9,1.72,1.125
  cam.target 0,1.64,0
  cam.lens 85
shot headless 1 1.5 subject=Extra
  Other.anim stand
  cam.eye 0,0.9,3.2
  cam.target 0,0.7,0
  cam.lens 50
"""


def hand_set_shots(dai, check, project):
    dai.ok("scene.add", project=project, name="Table", size=[1.6, 1.0, 0.4], position=[0, 0.5, 0.5])
    dai.ok("scene.add", project=project, name="Other", position=[0.48, 0, 0.6], motion="static", props={"node.asset": "extra.glb"})
    with open(os.path.join(project, "hand_set.film"), "w") as f:
        f.write(HAND_SET)
    found = dai.ok("film.check", project=project, film="hand_set.film", every=0, size=160)["findings"]
    kinds = {shot: {f["kind"] for f in found if f["shot"] == shot} for shot in ("face", "behind", "headless")}
    check(not kinds["face"] & {"subject", "headroom", "hidden", "small"}, "a close shot of a face is no fault: %s" % found)
    check("hidden" in kinds["behind"], "a head before the face is told: %s" % found)
    check("headroom" in kinds["headless"], "a body without its head is told: %s" % found)


def people_checks(dai, check, out_dir, png_samples):
    options = dai.ok("human.options")
    check({"person", "face", "clothes", "hair", "expressions", "channels"} <= set(options), "human.options lists everything")
    check(len(options["channels"]) == 67, "52 channels of a face and 15 of speech")
    said = dai.ok("human.describe", text="an old man with a grey beard and a blue sweater, pirate")
    check(said["human"]["beard_color"] == "grey" and said["ignored"] == ["pirate"], "human.describe reads a sentence")
    spoken = os.path.join(out_dir, "spoken.glb")
    recipe_file = os.path.join(out_dir, "spoken.json")
    with open(recipe_file, "w") as f:
        json.dump({"name": "spoken", "human": {"describe": "a young woman with a black ponytail", "age": 40}}, f)
    dai.ok("model.build", recipe=recipe_file, out=spoken)
    check(os.path.getsize(spoken) > 0, "a recipe may describe its person in one sentence")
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
        hands_the_right_way(check, glb)
        dai.ok("human.sheet", model=glb, out=os.path.join(out_dir, "sheet.png"), width=64, height=80)
        project = face_in_a_scene(dai, check, out_dir, recipe, png_samples)
        hand_set_shots(dai, check, project)


if __name__ == "__main__":
    import sys
    import tempfile

    import test_agent

    agent = test_agent.Dai()
    with tempfile.TemporaryDirectory() as folder:
        people_checks(agent, test_agent.check, folder, test_agent.png_samples)
        agent.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

"""Library motions (motion.*) on a modelled figure, through build/dai."""
import json
import os
import shutil
import subprocess
import glob

from agent_clip_mix import clip_mix_checks

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIGURE = os.path.join(ROOT, "examples", "models", "explorer.json")


def build_figure(dai, check, out_dir):
    with open(FIGURE) as handle:
        recipe = json.load(handle)
    recipe["clips"] = [{"name": "walk", "motion": "walk"}]
    # the recipe names its textures relative to its own folder
    shutil.copytree(os.path.join(os.path.dirname(FIGURE), "textures"), os.path.join(out_dir, "textures"), dirs_exist_ok=True)
    path = os.path.join(out_dir, "walker.json")
    with open(path, "w") as handle:
        json.dump(recipe, handle)
    glb = os.path.join(out_dir, "walker.glb")
    dai.ok("model.build", recipe=path, out=glb)
    check(os.path.getsize(glb) > 1000, "a recipe takes a library motion as a clip")
    return glb


def contents(path):
    with open(path, "rb") as handle:
        return handle.read()


def dog_recipe():
    def capsule(a, b, radius):
        return {"shape": "capsule", "a": a, "b": b, "radius": radius}
    nodes = [capsule([0, 0.62, -0.4], [0, 0.64, 0.35], 0.16), capsule([0, 0.68, 0.4], [0, 0.95, 0.62], 0.08),
             capsule([0, 0.95, 0.62], [0, 0.93, 0.82], 0.09)]
    for x in (0.14, -0.14):
        nodes += [capsule([x, 0.55, z], [x, 0.04, z], 0.05) for z in (0.32, -0.38)]
    return {"name": "dog", "materials": {"fur": {"color": [0.4, 0.3, 0.2]}},
            "parts": [{"name": "body", "material": "fur", "triangles": 1500,
                       "shape": {"type": "sdf", "cell": 0.02, "blend": 0.04, "nodes": nodes}}]}


def rig_checks(dai, check, out_dir, walker):
    """model.rig: a biped gets its skeleton back, a four legged animal one of its own."""
    rigged, again = os.path.join(out_dir, "rigged_a.glb"), os.path.join(out_dir, "rigged_b.glb")
    answer = dai.ok("model.rig", model=walker, out=rigged)
    dai.ok("model.rig", model=walker, out=again)
    check(contents(rigged) == contents(again), "rigging twice gives the same bytes")
    knee = answer["joints"]["knee_l"]
    check(answer["kind"] == "biped" and abs(knee[0] - 0.115) < 0.06 and abs(knee[1] - 0.52) < 0.08,
          "the knee of the explorer is found: %s %s" % (answer["kind"], knee))
    applied = dai.ok("motion.apply", model=rigged, clips=["walk"], out=rigged)
    check(applied["clips"][0]["quality"]["foot_slide_cm"] < 1, "a freshly rigged figure walks: %s" % applied)
    recipe, dog = os.path.join(out_dir, "dog.json"), os.path.join(out_dir, "dog.glb")
    with open(recipe, "w") as handle:
        json.dump(dog_recipe(), handle)
    dai.ok("model.build", recipe=recipe, out=dog)
    beast = dai.ok("model.rig", model=dog, out=dog)
    paw = beast["joints"]["wrist_l"]
    check(beast["kind"] == "quadruped" and abs(paw[0] - 0.14) < 0.04 and abs(paw[2] - 0.32) < 0.06,
          "a dog's front leg is found: %s %s" % (beast["kind"], paw))


def scratch_checks(check, out_dir, binary):
    """Two commands at once must not share scratch files."""
    runs = [subprocess.Popen([binary, "motion.render", "motion=walk", "out=%s/twin_%d.png" % (out_dir, i), "frames=4",
                              "width=160", "height=160"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True,
                             cwd=ROOT) for i in range(2)]
    answers = [run.communicate(timeout=600)[0] for run in runs]
    check(all('"ok":true' in answer for answer in answers), "two motion.render at once both work: %s" % answers)
    own_way = [path for path in glob.glob(os.path.join(ROOT, "src", "**", "*.*pp"), recursive=True)
               if not path.endswith("dai_temp_dir.hpp") and b"temp_directory_path" in contents(path)]
    check(not own_way, "scratch space comes from dai_temp_dir.hpp only: %s" % own_way)


def motion_checks(dai, check, out_dir, binary=os.path.join(ROOT, "build", "dai")):
    glb = build_figure(dai, check, out_dir)
    found = dai.ok("motion.find", query="gehen", limit=3)
    check("walk" in json.dumps(found), "motion.find understands German: %s" % found)
    first, second = os.path.join(out_dir, "sit_a.glb"), os.path.join(out_dir, "sit_b.glb")
    answer = dai.ok("motion.apply", model=glb, clips=["walk", "sit_talking"], out=first)
    dai.ok("motion.apply", model=glb, clips=["walk", "sit_talking"], out=second)
    check(contents(first) == contents(second), "two runs give the same bytes")
    quality = answer["clips"][0]["quality"]
    check(quality["foot_slide_cm"] < 1 and quality["foot_below_floor_cm"] < 1 and quality["loop_jump_cm"] < 1,
          "the walk stands on the figure: %s" % quality)
    picture = os.path.join(out_dir, "walk_strip.png")
    dai.ok("motion.render", motion="walk", model=glb, out=picture, frames=4, width=160, height=160)
    check(os.path.getsize(picture) > 1000, "motion.render writes its pictures")
    dai.error("E_NOT_FOUND", "motion.info", name="no_such_motion")
    rig_checks(dai, check, out_dir, glb)
    clip_mix_checks(dai, check, glb, out_dir)
    scratch_checks(check, out_dir, binary)
    voice = os.path.join(out_dir, "line.wav")
    dai.ok("voice.speak", text="Open the door please", lang="en", out=voice)
    track = dai.ok("motion.lips", wav=voice, text="Open the door please", lang="en")
    check(max(track["channels"]["jawOpen"]) > 0.2 and len(track["channels"]["jawOpen"]) == track["frames"],
          "motion.lips opens the mouth: %s frames" % track["frames"])


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    motion_checks(session, test_agent.check, os.path.abspath(sys.argv[1]), test_agent.DAI)
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

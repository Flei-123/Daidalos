"""Library motions (motion.*) on a modelled figure, through build/dai."""
import json
import os
import shutil
import subprocess
import glob

from agent_clip_mix import clip_mix_checks
from agent_rig import rig_checks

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

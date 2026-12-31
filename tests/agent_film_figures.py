"""People who move: a walk follows the node, a stop ends it, every footfall is heard, and
film.check names what slides, walks on the spot or jumps. Part of tests/agent_film.py.

    python3 tests/agent_film_figures.py
"""
import json
import os

# Walks 2.4 m towards +Z in two seconds, then stands.
STROLL = """
let pace = 1.2;
var z = 0;
var t = 0;
function frame() {
  t += state.dt;
  if (t <= 2) z += pace * state.dt;
  self.position = [0, 0, z];
  kit.clip(self, "walk");
}
"""

WALKER = {"name": "walker", "human": {"age": 40, "gender": "male", "seed": 3},
          "clips": [{"name": "walk", "motion": "walk_formal"}, {"name": "idle", "motion": "idle_neutral"},
                    {"name": "startle", "motion": "scared_recoil"}],
          "bake": {"size": 256, "ao_rays": 1}}

FILM = """
size 320x180
fps 24
scene scenes/main.daidalos
effects look=plain quality=low
shot walk 0 3.5 warmup=1
  cam.eye 6,1.2,1.2
  cam.target 0,0.9,1.2
  Walker.anim walk
  Walker.transform.position 0:0,0,0 2:0,0,2.4 ease=linear
"""


# A clip made to run once, shown far longer than it lasts.
ONCE = """
size 320x180
fps 24
scene scenes/main.daidalos
effects look=plain quality=low
shot once 0 4 warmup=2
  cam.eye 6,1.2,0
  cam.target 0,0.9,0
  Walker.anim startle
"""


def kinds(dai, project, name, text):
    with open(os.path.join(project, name), "w") as f:
        f.write(text)
    found = dai.ok("film.check", project=project, film=name, every=0, size=160)["findings"]
    return {f["kind"] for f in found}


def figure_checks(dai, check, tmp):
    project = os.path.join(tmp, "Stroll")
    dai.ok("project.create", path=project)
    recipe = os.path.join(project, "walker.json")
    with open(recipe, "w") as f:
        json.dump(WALKER, f)
    dai.ok("model.build", recipe=recipe, out=os.path.join(project, "assets", "walker.glb"))
    dai.ok("script.write", project=project, path="stroll.js", source=STROLL)
    dai.ok("scene.add", project=project, name="Floor", size=[8, 0.2, 12], position=[0, -0.1, 2], motion="static",
           props={"touch.material": "stone"})
    dai.ok("scene.add", project=project, name="Walker", kind="empty", position=[0, 0, 0], rotation=[0, 0, 0],
           props={"node.asset": "walker.glb", "renderer.enabled": 1})

    seen = kinds(dai, project, "good.film", FILM)
    check(not seen & {"slide", "treadmill", "snap"}, "a walk that follows the way is clean: %s" % sorted(seen))
    seen = kinds(dai, project, "paced.film", FILM + "  Walker.anim_speed 0:1\n")
    check("treadmill" in seen, "a walk at its own pace goes on where the node stops: %s" % sorted(seen))
    seen = kinds(dai, project, "hurried.film", FILM.replace("2:0,0,2.4", "2:0,0,4.8") + "  Walker.anim_speed 0:1\n")
    check("slide" in seen, "a walk slower than the way slides: %s" % sorted(seen))

    seen = kinds(dai, project, "once.film", ONCE)
    check(not seen & {"treadmill", "snap"}, "a clip that runs once holds its end: %s" % sorted(seen))

    dai.ok("scene.set", project=project, node="Walker", script="stroll.js")
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=300)
    steps = [e for e in dai.ok("state.events", kind="touch", limit=200)["events"] if e["a"] == "touch_stone_step"]
    ticks = [e["tick"] for e in steps]
    check(len(ticks) >= 3, "footfalls on stone are heard: %s" % ticks)
    check(all(t <= 120 + 45 for t in ticks), "none once it stands: %s" % ticks)


if __name__ == "__main__":
    import sys
    import tempfile
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    with tempfile.TemporaryDirectory() as tmp:
        figure_checks(session, test_agent.check, tmp)
        session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

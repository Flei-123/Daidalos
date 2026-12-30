"""The playtest bot, the scene budget and the style rules, through build/dai."""
import json
import os

GAME_JS = """function frame() {
    var goal = scene.find("Goal");
    game.player(self, "walk");
    game.objective(goal);
    kit.walk(self, {speed: 5});
    if (kit.distance(self, goal) < 1.5) { game.win("touched the goal"); }
}
"""


def build_course(dai, project):
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Floor", size=[30, 1, 30], position=[0, -0.5, 0],
           motion="static", color=[0.4, 0.5, 0.4])
    dai.ok("scene.add", project=project, name="Hero", size=[1, 1, 1], position=[0, 0.5, 0],
           motion="dynamic", color=[0.9, 0.3, 0.2])
    dai.ok("scene.add", project=project, name="Goal", size=[1, 1, 1], position=[8, 0.5, -6],
           motion="static", color=[0.9, 0.8, 0.2])
    dai.ok("scene.add", project=project, name="Camera", kind="camera", position=[0, 12, 12],
           look_at=[0, 0, 0])
    dai.ok("scene.add", project=project, name="Sun", kind="light", light="sun",
           look_at=[3, 8, 5], intensity=1.2)
    dai.ok("script.write", project=project, path="game.js", source=GAME_JS, attach="Hero")


def bot(dai, check, project, out_dir):
    found = dai.ok("playtest", project=project, ticks=600, out=os.path.join(out_dir, "findings"))
    runs = {r["style"]: r["outcome"] for r in found["runs"]}
    check(runs["goal"] == "won" and runs["idle"] == "running", "playtest outcomes: %s" % runs)
    check(found["count"] == 0 and found["warnings"] == [], "a fair course has no findings: %s" % found)

    dai.ok("scene.add", project=project, name="Wall", size=[1, 8, 30], position=[4, 4, 0],
           motion="static")
    found = dai.ok("playtest", project=project, ticks=900, styles=["goal"],
                   out=os.path.join(out_dir, "walled"))
    kinds = {f["kind"]: f for f in found["findings"]}
    check(list(kinds) == ["unreachable"], "a walled goal is reported: %s" % found["findings"])
    if "unreachable" in kinds:
        stuck = kinds["unreachable"]
        check(os.path.getsize(stuck["picture"]) > 1000 and stuck["tick"] > 0, "with picture: %s" % stuck)
        loaded = dai.ok("state.load", file=stuck["state"], project=project, verify=True)
        check(loaded["tick"] == stuck["tick"] and loaded["match"], "the finding loads: %s" % loaded)
    again = dai.ok("playtest", project=project, ticks=900, styles=["goal"])
    check([f["tick"] for f in again["findings"]] == [f["tick"] for f in found["findings"]],
          "the bot is deterministic")
    dai.ok("scene.remove", project=project, node="Wall")
    dai.error("E_BAD_PARAM", "playtest", project=project, styles=["perfect"])


def budget(dai, check, project):
    check("budget" not in dai.ok("perf", project=project, ticks=3), "no budget file, no verdict")
    path = os.path.join(project, "scenes", "main.budget.json")
    steps = {"steps": [{"cmd": "perf", "args": {"ticks": 3}, "expect": {"budget.over": []}}]}
    os.makedirs(os.path.join(project, "checks"), exist_ok=True)
    with open(os.path.join(project, "checks", "budget.json"), "w") as f:
        json.dump(steps, f)
    for limit, passes in ((100000, True), (5, False)):
        with open(path, "w") as f:
            json.dump({"triangles": limit, "texture_mb": 4096}, f)
        verdict = dai.ok("perf", project=project, ticks=3)["budget"]
        check((verdict["over"] == []) == passes, "budget of %d triangles: %s" % (limit, verdict))
        answer = dai.raw("check", project=project, name="budget")
        check(answer["ok"] == passes, "the check turns red over budget: %s" % answer)
    with open(path, "w") as f:
        json.dump({"triangels": 5}, f)
    dai.error("E_BAD_PARAM", "perf", project=project, ticks=1)
    os.remove(path)
    os.remove(os.path.join(project, "checks", "budget.json"))


def style(dai, check, project):
    dai.error("E_NOT_FOUND", "style.check", project=project)
    rules = {"palette": ["#66804d", "#e64d33", "#e6cc33"], "sun_intensity": [1.0, 1.4],
             "object_size": [0.5, 40]}
    with open(os.path.join(project, "style.json"), "w") as f:
        json.dump(rules, f)
    clean = dai.ok("style.check", project=project)
    check(clean["count"] == 0, "the course keeps its style: %s" % clean)
    dai.ok("scene.add", project=project, name="Stray", size=[0.1, 0.1, 0.1], color=[0.1, 0.1, 0.9])
    rules = sorted(d["rule"] for d in dai.ok("style.check", project=project)["deviations"])
    check(rules == ["object_size", "palette"], "a stray object is named: %s" % rules)


def many_nodes(dai, check, project):
    """A list of nodes lands in the scene as one, in order, or not at all."""
    scene = dict(project=project, scene="scenes/list.daidalos")
    dai.ok("scene.create", **scene)
    ids = dai.ok("scene.add_many", nodes=[{"name": "Table", "size": [2, 1, 1]}, {"name": "Cup", "kind": "sphere", "parent": "Table"}],
                 **scene)["ids"]
    listed = [(n["id"], n["name"]) for n in dai.ok("scene.inspect", **scene)["nodes"]]
    check(listed == list(zip(ids, ["Table", "Cup"])), "a list of nodes is added: %s" % listed)
    dai.error("E_BAD_PARAM", "scene.add_many", nodes=[{"name": "Lamp"}, {"kind": "box"}], **scene)
    check(len(dai.ok("scene.inspect", **scene)["nodes"]) == 2, "a list with a fault adds nothing")


def tool_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "Course")
    build_course(dai, project)
    bot(dai, check, project, out_dir)
    budget(dai, check, project)
    style(dai, check, project)
    many_nodes(dai, check, project)

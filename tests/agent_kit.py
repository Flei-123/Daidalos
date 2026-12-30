"""The ready made parts (kit.*) and the hit feedback, driven through build/dai."""
import math
import os

SCRIPTS = {
    "hero.js": ('Hero', 'function frame() { kit.walk(self, {speed: 4}); }'),
    "dragon.js": ('Dragon', 'function frame() { kit.fly(self, {speed: 10}); }'),
    "eye.js": ('Camera', 'function frame() { kit.follow(self, scene.find("Hero"), {smooth: 0});\n'
              '                     store.set("scene-view", ui.viewport().join("x")); }'),
    "wolf.js": ('Wolf', 'function frame() {\n'
                '    var seen = kit.enemy(self, {target: scene.find("Hero"), chaseSpeed: 3, sight: 7, fov: 360});\n'
                '    if (seen.reached) {\n'
                '        if (!this.bitten) { kit.hit(scene.find("Hero"), {sound: "bite"}); game.lose("bitten"); }\n'
                '        this.bitten = true;\n'
                '    }\n'
                '}'),
}


def build_arena(dai, project):
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Floor", size=[60, 1, 60], position=[0, -0.5, 0],
           motion="static", color=[0.4, 0.5, 0.4])
    dai.ok("scene.add", project=project, name="Hero", size=[1, 1, 1], position=[0, 0.5, 0],
           motion="dynamic", color=[0.9, 0.3, 0.2])
    dai.ok("scene.add", project=project, name="Wolf", size=[1, 1, 1], position=[10, 0.5, 0],
           motion="dynamic", color=[0.3, 0.3, 0.3])
    # A figure with a model below it: turning the body must not put it back to its start.
    dai.ok("scene.add", project=project, name="Muzzle", parent="Wolf", size=[0.3, 0.3, 0.5],
           position=[0, 0.2, -0.7], color=[0.2, 0.2, 0.2], props={"rigidbody.enabled": False})
    dai.ok("scene.add", project=project, name="Dragon", size=[1, 1, 2], position=[-10, 6, 0],
           motion="dynamic", color=[0.2, 0.6, 0.3])
    dai.ok("scene.add", project=project, name="Camera", kind="camera", position=[0, 4, 8],
           look_at=[0, 0, 0])
    dai.ok("scene.add", project=project, name="Sun", kind="light", light="sun",
           look_at=[3, 8, 5], intensity=1.2)
    for path, (node, source) in SCRIPTS.items():
        dai.ok("script.write", project=project, path=path, source=source, attach=node)


def where(dai, name):
    return dai.ok("state.query", nodes=[name])["nodes"][0]["pos"]


def flight(dai, check, project):
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=30)
    start = where(dai, "Dragon")
    dai.ok("sim.step", ticks=60)
    level = where(dai, "Dragon")
    check(abs(level[1] - start[1]) < 0.3 and start[2] - level[2] > 8, "kit.fly holds its height: %s" % level)
    dai.ok("sim.step", ticks=45, hold=["w"])
    check(where(dai, "Dragon")[1] > level[1] + 2, "kit.fly climbs on w")


def walking_and_camera(dai, check, project):
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=30)
    dai.ok("sim.step", ticks=30, hold=["w"])
    hero = where(dai, "Hero")
    check(hero[2] < -1.5 and abs(hero[0]) < 0.1, "kit.walk goes forward along -Z: %s" % hero)
    eye, hero = where(dai, "Camera"), where(dai, "Hero")
    check(abs(eye[0] - hero[0]) < 0.2 and abs(eye[2] - hero[2] - 8) < 0.2, "kit.follow: %s" % eye)


def chase_and_hit(dai, check, project):
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=60)
    check(abs(where(dai, "Wolf")[0] - 10) < 0.2, "the wolf waits out of sight")
    answer = dai.ok("sim.step", ticks=200, hold=["d"])
    check(answer.get("goal", {}).get("outcome") == "lost", "the wolf reaches the hero: %s" % answer)
    wolf, muzzle = where(dai, "Wolf"), where(dai, "Muzzle")
    check(math.dist(wolf, muzzle) < 0.9, "what hangs below the wolf came along: %s %s" % (wolf, muzzle))
    sounds = dai.ok("state.events", kind="audio")["events"]
    check(len(sounds) == 1, "kit.hit asks for its sound once: %s" % sounds)


def turning(dai, check, project):
    dai.ok("sim.start", project=project)
    dai.ok("script.eval", code="kit.turn(scene.find('Wolf'), Math.PI)")
    wolf, muzzle = where(dai, "Wolf"), where(dai, "Muzzle")
    check(abs(muzzle[2] - wolf[2] - 0.7) < 0.05, "kit.turn without a pitch turns round what hangs below: %s" % muzzle)


LEAN_JS = """function frame() {
    kit.follow(self, scene.find("Rider"), {distance: 6, height: 2, smooth: 0, clear: input.key("c") ? 0.3 : 0,
                                           lean: input.key("l") > 0, turn: 0.1});
}"""


def camera_in_a_loop(dai, check, out_dir):
    project = os.path.join(out_dir, "Loop")
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Rider", position=[0, 10, 0], size=[1, 1, 2], rotation=[180, 180, 0],
           props={"rigidbody.enabled": False})
    dai.ok("scene.add", project=project, name="Wall", position=[0, 10, 3], size=[20, 20, 0.2], motion="static")
    dai.ok("scene.add", project=project, name="Eye", kind="camera", position=[0, 12, 6])
    dai.ok("script.write", project=project, path="eye.js", source=LEAN_JS, attach="Eye")
    dai.ok("sim.start", project=project)
    upper = "kit.rotated(node.getRot(scene.find('Eye')), [0, 1, 0])[1]"
    for keys, height, side, up in (([], 12, 6, 1), (["l"], 8, 6, -1), ([], 12, 6, 1)):
        dai.ok("sim.step", ticks=120, hold=keys)
        eye, top = where(dai, "Eye"), dai.ok("script.eval", code=upper)["value"]
        check(abs(eye[1] - height) < 0.05 and abs(abs(eye[2]) - side) < 0.05 and float(top) * up > 0.9,
              "kit.follow lean %s: %s, up %s" % (keys, eye, top))
    dai.ok("sim.step", ticks=2, hold=["c"])
    check(1.5 < where(dai, "Eye")[2] < 2.8, "kit.follow clear stays in front of the wall: %s" % where(dai, "Eye"))


def feel_picture(dai, check, project, out_dir):
    pictures = []
    for switch in ("on", "off"):
        path = os.path.join(out_dir, "feel_%s.png" % switch)
        dai.ok("sim.start", project=project, feel=switch)
        dai.ok("sim.step", ticks=30)
        dai.ok("script.eval", code="kit.hit(scene.find('Hero'), {freeze: 0})")
        dai.ok("sim.step", ticks=3)
        dai.ok("render.shot", out=path, width=320, height=180)
        with open(path, "rb") as f:
            pictures.append(f.read())
    dai.ok("render.shot", out=path, width=320, height=180, ticks=1)
    seen = dai.ok("script.eval", code="store.get('scene-view')")["value"]
    check(seen == "480x270", "behaviours lay out in the units of the picture asked for: %s" % seen)
    check(pictures[0] != pictures[1], "shake and particles show in the picture")


def kit_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "Arena")
    build_arena(dai, project)
    flight(dai, check, project)
    walking_and_camera(dai, check, project)
    chase_and_hit(dai, check, project)
    turning(dai, check, project)
    feel_picture(dai, check, project, out_dir)
    camera_in_a_loop(dai, check, out_dir)
    dai.ok("sim.stop")

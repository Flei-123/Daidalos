"""scene.check and model.hitbox: every fault once, each beside a clean twin that must stay silent."""
import json
import os

from agent_film_video import write_png
from agent_rays import value

PLASTIC = {"m": {"color": [0.5, 0.5, 0.5], "roughness": 0.6}}
FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples", "models")


def box(size, at):
    return {"type": "box", "size": size, "at": at}


def part(name, *shapes):
    return {"name": name, "material": "m", "shapes": list(shapes)}


class Stage:
    def __init__(self, dai, out_dir):
        self.dai, self.out = dai, out_dir
        self.project = os.path.join(out_dir, "CheckStage")
        dai.ok("project.create", path=self.project)
        self.models = os.path.join(self.project, "assets", "models")
        os.makedirs(self.models, exist_ok=True)

    def build(self, name, parts, **more):
        recipe = os.path.join(self.out, name + ".json")
        with open(recipe, "w") as f:
            json.dump(dict(name=name, materials=PLASTIC, parts=parts, **more), f)
        return self.dai.ok("model.build", recipe=recipe, out=os.path.join(self.models, name + ".glb"))

    def add(self, name, **args):
        self.dai.ok("scene.add", project=self.project, name=name, **args)

    def model(self, name, model, position, body=False):
        self.add(name, size=[1, 1, 1], position=position,
                 props={"node.asset": "models/%s.glb" % model, **({} if body else {"rigidbody.enabled": 0})})

    def block(self, name, size, position):
        self.add(name, size=size, position=position, motion="static")


def words(at_y):
    """Letters as thin plates: what writing looks like to the check."""
    return [box([0.04, 0.06, 0.001], [-0.2 + 0.07 * i, at_y, 0.0045]) for i in range(6)]


def turned(name, *profile):
    return {"name": name, "material": "m", "shape": {"type": "lathe", "profile": [list(p) for p in profile], "segments": 32}}


def cushion_bed():
    """A soft cover placed by hand at a guessed height: the mattress under it shows through."""
    mattress = {"type": "cushion", "size": [0.86, 0.14, 1.9], "cell": 0.03, "fill": 0.98, "fullness": 1.01,
                "seam": 0.995, "taper": 0.01, "seed": 14}
    cover = {"type": "cushion", "size": [0.9, 0.05, 1.15], "cell": 0.03, "fill": 0.8, "fullness": 1.03, "seam": 0.99,
             "taper": 0.02, "seed": 16}
    return [{"name": "mattress", "material": "m", "at": [0, 0.595, 0], "shape": mattress},
            {"name": "cover", "material": "m", "at": [0, 0.7, 0.35], "shape": cover}]


def layer_parts(stage, check):
    """comes_through: each fault beside the construction that looks like it in numbers."""
    def through(name, parts):
        return [t["part"] for t in stage.build(name, parts)["comesThrough"]]

    body = box([0.9, 0.14, 1.9], [0, 0.07, 0])
    cover = part("cover", box([0.94, 0.03, 1.0], [0, 0.156, 0.2]))
    cloth = part("cover", box([0.9, 0.03, 0.9], [0, 0.156, 0]))

    def peak(name, top):
        return [turned("mattress", (0, 0), (0.5, 0), (0.5, 0.14), (0.35, 0.14), (0.35, top), (0, top)), cloth]

    faults = {"a mattress through its cover": through("bed", cushion_bed()),
              "a bump just breaking through a cloth": through("bump", peak("bump", 0.19))}
    for what, seen in faults.items():
        check(seen == ["mattress"], "model.build sees %s: %s" % (what, seen))
    clean = {"a cover lying on it": through("madebed", [part("mattress", body), cover]),
             "legs stuck into a top": through("table", [part("top", box([1.2, 0.05, 0.7], [0, 0.75, 0]))] +
                                              [part("leg%d" % i, box([0.06, 0.74, 0.06], [x, 0.37, z]))
                                               for i, (x, z) in enumerate([(-0.55, -0.3), (0.55, -0.3),
                                                                           (-0.55, 0.3), (0.55, 0.3)])]),
             "a block standing far through a cloth": through("post", peak("post", 0.35)),
             "a beam through a plate in the air": through("beam", [part("plate", box([1, 0.03, 1], [0, 0.8, 0])),
                                                               part("beam", box([0.4, 0.6, 0.4], [0, 0.53, 0]))]),
             "a door set into a wall": through("door", [part("wall", box([1.0, 2.1, 0.05], [0, 1.05, 0])),
                                                        part("door", box([0.8, 1.9, 0.05], [0, 1.0, 0.02]))])}
    for what, seen in clean.items():
        check(seen == [], "and not %s: %s" % (what, seen))


def build_parts(stage):
    sign = [part("sheet", box([0.6, 0.3, 0.004], [0, 0, 0.002])), part("words", *words(0))]
    stage.build("sign", sign)
    for name in ("chest", "trunk"):      # two models: equal faults of one model are folded
        stage.build(name, [part(name, box([1.2, 1.0, 1.2], [0, 0.5, 0]))], hitbox=False)
    stage.build("doorframe", [part("frame", box([0.15, 2.1, 0.15], [-0.6, 1.05, 0]), box([0.15, 2.1, 0.15], [0.6, 1.05, 0]),
                                   box([1.35, 0.15, 0.15], [0, 2.17, 0]))])
    stage.build("cabinet", [part("body", box([0.8, 1.2, 0.5], [0, 0.6, 0]))])
    stage.build("rag", [part("rag", box([0.8, 1.2, 0.5], [0, 0.6, 0]))], hitbox=False)


def build_scene(stage):
    stage.block("Floor", [14, 0.2, 14], [0, -0.1, 0])
    stage.block("Wall", [8, 2.6, 0.2], [0, 1.3, -4])
    # A sign with a post through it, and one on a free area.
    stage.model("Covered", "sign", [-2, 1.5, -3.9])
    stage.block("Post", [0.08, 2.4, 0.08], [-1.95, 1.2, -3.88])
    stage.model("Free", "sign", [0, 1.5, -3.9])
    # A rail that vanishes in the wall, and one that ends in a flange.
    stage.add("BareRail", kind="cylinder", size=[0.04, 1.2, 0.04], position=[1.5, 1.0, -3.3], rotation=[90, 0, 0])
    stage.add("Rail", kind="cylinder", size=[0.04, 1.2, 0.04], position=[2.5, 1.0, -3.3], rotation=[90, 0, 0])
    stage.block("Flange", [0.12, 0.12, 0.02], [2.5, 1.0, -3.9])
    # Furniture with and without something to bump into.
    stage.model("Ghost", "cabinet", [-4, 0, 1])
    stage.model("Solid", "cabinet", [-2, 0, 1], body=True)
    stage.model("Door", "doorframe", [1, 0, 1], body=True)
    stage.add("Huge", size=[1, 1, 1], position=[4, 0.5, 1], props={"node.asset": "models/rag.glb"}, motion="static")
    stage.dai.ok("scene.set", project=stage.project, node="Huge", size=[3, 3, 3])
    # Invisible blocks smaller than what is seen: 15 cm short of it one brushes, 45 cm short one walks in.
    for name, model, block, x, width in (("Brushed", "trunk", "BrushedBlock", 3, 0.9),
                                         ("Sunk", "chest", "SunkBlock", -4, 0.3)):
        stage.model(name, model, [x, 0, 4.5])
        stage.block(block, [width, 0.9, width], [x, 0.45, 4.5])
    figure(stage)


def figure(stage):
    """A leg that stands clear of the bench until its clip swings it forward into it."""
    skeleton = [{"name": "hip", "pos": [0, 0.9, 0], "radius": 0.1},
                {"name": "knee", "parent": "hip", "pos": [0, 0.5, 0], "radius": 0.07}]
    shin = dict(part("shin", {"type": "loft", "path": [[0, 0.04, 0], [0, 0.48, 0]], "radius": 0.08, "segments": 12,
                              "rings": 16}), rigid="knee")
    kick = {"name": "kick", "duration": 1, "tracks": [{"joint": "knee", "move": {"keys": [[0, 0, 0, 0], [1, 0, 0, 0.5]]}}]}
    stage.build("leg", [shin], skeleton=skeleton, clips=[kick])
    stage.build("bench", [part("seat", box([0.8, 0.5, 0.5], [0, 0.25, 0]))])
    folder = os.path.join(stage.project, "assets")
    with open(os.path.join(folder, "kick.js"), "w") as f:
        f.write('function frame() { kit.clip(self, "kick", { once: true }); }\n')
    stage.model("Bench", "bench", [-1, 0, 3.5], body=True)
    stage.model("Kicker", "leg", [-1, 0, 3])
    stage.dai.ok("scene.set", project=stage.project, node="Kicker", script="kick.js")


def corner(stage, check):
    """Two bars that meet at a corner: the part listed later owns the shared square, from everywhere."""
    colours = {"red": {"color": [0.8, 0.02, 0.02], "roughness": 0.8}, "blue": {"color": [0.02, 0.02, 0.8], "roughness": 0.8}}
    recipe = os.path.join(stage.out, "corner.json")
    bars = [{"name": "along", "material": "red", "shapes": [box([1.0, 0.1, 0.1], [0.45, 0, 0])]},
            {"name": "across", "material": "blue", "shapes": [box([0.1, 0.1, 1.0], [0, 0, 0.45])]}]
    with open(recipe, "w") as f:
        json.dump({"name": "corner", "materials": colours, "parts": bars}, f)
    model = os.path.join(stage.models, "corner.glb")
    report = stage.dai.ok("model.build", recipe=recipe, out=model)
    check(report["sharedPlanesSettled"] == 1, "one shared plane is settled: %s" % report["sharedPlanesSettled"])
    for away in (1, 4, 12):
        picture = os.path.join(stage.out, "corner%d.png" % away)
        stage.dai.ok("model.render", model=model, out=picture, views=[[0, 89], [30, 55], [70, 30]], focus=[0, 0.05, 0],
                     radius=0.05, away=away, width=200, height=200, columns=3)
        from test_agent import png_samples        # late: test_agent imports this module
        width, _, pixels = png_samples(picture, step=1)
        # The middle of each view looks at the shared square.
        reach = max(2, 24 // away)
        red = sum(1 for view in range(3) for y in range(100 - reach, 100 + reach)
                  for x in range(200 * view + 100 - reach, 200 * view + 100 + reach) if pixels[y * (width - 1) + x][0] > pixels[y * (width - 1) + x][2])
        check(red == 0, "%d times away no pixel of the square shows the other bar: %d" % (away, red))


def shared_planes(stage, check):
    stage.block("SlabA", [1, 0.1, 1], [5, 0.05, -2])
    stage.block("SlabB", [1, 0.1, 1], [5.6, 0.05, -2])
    stage.block("Crate", [0.5, 0.5, 0.5], [-5, 0.25, -2])
    findings = stage.dai.ok("scene.check", project=stage.project, ticks=1, limit=300)["findings"]
    check(found(findings, "shared_plane", "SlabA"), "two slabs in one plane flicker")
    check(not found(findings, "shared_plane", "Crate"), "a crate on the floor does not")


def stretched_pictures(stage, check):
    """Two roads of one picture: worn once per face, and in metres."""
    write_png(os.path.join(stage.project, "assets", "ground.png"), 8, 8, (90, 80, 70))
    for road, text, z in (("Smeared", "", 40), ("Paved", "triplanar 1\ntriplanar_scale 2\n", 60)):
        with open(os.path.join(stage.project, "assets", road + ".daimat"), "w") as f:
            f.write("daidalos-material 1\nbase_color_map ground.png\n" + text)
        stage.add(road, size=[60, 0.1, 6], position=[0, 0.05, z], motion="static", props={"material": road + ".daimat"})
    findings = stage.dai.ok("scene.check", project=stage.project, ticks=1, limit=300)["findings"]
    seen = [f["node"] for f in findings if f["kind"] == "stretched_picture"]
    check(seen == ["Smeared"], "only the road without metres is stretched: %s" % seen)


def found(findings, kind, node):
    return [f for f in findings if f["kind"] == kind and node in (f["node"], f.get("other"))]


def faults(stage, check):
    answer = stage.dai.ok("scene.check", project=stage.project, ticks=90, pictures=os.path.join(stage.out, "check"), most=3)
    findings = answer["findings"]
    seen = [(f["kind"], f["node"], f.get("other")) for f in findings]
    for kind, node in (("covered_text", "Covered"), ("bare_end", "BareRail"), ("no_collision", "Ghost"),
                       ("no_collision", "Sunk"), ("hitbox_size", "Huge")):
        check(found(findings, kind, node), "scene.check finds %s at %s: %s" % (kind, node, seen))
    for node in ("Free", "Rail", "Solid", "Door", "Brushed"):
        check(not [f for f in findings if f["node"] == node], "the clean twin %s stays silent: %s" % (node, seen))
    check(found(findings, "figure_through", "Kicker"), "the posed leg goes through the bench: %s" % seen)
    check(findings[0]["kind"] == "covered_text", "a covered sign comes first: %s" % seen)
    check(os.path.getsize(findings[0]["picture"]) > 1000, "a finding has its picture")


def dark_pictures(stage, check):
    """A scene without any light still gives pictures to judge, and stays dark itself."""
    from test_agent import png_samples        # late: test_agent imports this module
    stage.dai.ok("scene.add", project=stage.project, name="Night", kind="empty",
                 props={"environment": "sky=0,0,0 ground=0,0,0 ambient=0 fog=0 exposure=0.001"})
    findings = stage.dai.ok("scene.check", project=stage.project, ticks=1, pictures=os.path.join(stage.out, "night"),
                            most=1)["findings"]
    shot = os.path.join(stage.out, "night.png")
    stage.dai.ok("render.shot", project=stage.project, out=shot, hud=False)

    def brightness(path):
        pixels = png_samples(path, step=8)[2]
        return sum(sum(p[:3]) for p in pixels) / (3.0 * len(pixels))

    lit, dark = brightness(findings[0]["picture"]), brightness(shot)
    check(lit > 40, "the picture of a finding in the dark is lit: %.1f" % lit)
    check(dark < 10, "and the scene keeps its own light: %.1f" % dark)
    stage.dai.ok("scene.remove", project=stage.project, node="Night")


def exceptions(stage, check):
    path = os.path.join(stage.project, "settings", "check_allow.json")
    with open(path, "w") as f:
        json.dump([{"node": "Gho*", "reason": "a hologram"}], f)
    answer = stage.dai.ok("scene.check", project=stage.project, ticks=1)
    check(answer["allowed"] >= 1 and not found(answer["findings"], "no_collision", "Ghost"),
          "a marked exception is left out: %s" % answer["allowed"])
    with open(path, "w") as f:
        json.dump([{"node": "Ghost"}], f)
    stage.dai.error("E_BAD_PARAM", "scene.check", project=stage.project)
    os.remove(path)


def hitboxes(stage, check):
    door = os.path.join(stage.models, "doorframe.glb")
    picture = os.path.join(stage.out, "doorframe_hitbox.png")
    check(stage.dai.ok("model.hitbox", model=door, out=picture)["shapes"] == 3, "a door frame is three boxes")
    check(os.path.getsize(picture) > 1000, "model.hitbox draws them")
    check(stage.dai.ok("model.hitbox", model=os.path.join(stage.models, "cabinet.glb"))["shapes"] == 1,
          "a cabinet is one box")
    check(not os.path.exists(os.path.join(stage.models, "rag.glb.hit")), "\"hitbox\": false gets none")
    stage.dai.ok("sim.start", project=stage.project)
    stage.dai.ok("sim.step", ticks=2)
    through = value(stage.dai, "var h = physics.raycast([1, 1, 3], [0, 0, -1], 4); h ? h.point[2] : 99")
    post = value(stage.dai, "var h = physics.raycast([0.4, 1, 3], [0, 0, -1], 4); h ? h.point[2] : 99")
    check(through == 99 or through < 0, "one walks through the door frame: %s" % through)
    check(abs(post - 1.075) < 0.08, "and bumps into its post: %s" % post)
    stage.dai.ok("sim.stop")


def scene_check_checks(dai, check, out_dir):
    stage = Stage(dai, out_dir)
    layer_parts(stage, check)
    build_parts(stage)
    build_scene(stage)
    faults(stage, check)
    dark_pictures(stage, check)
    exceptions(stage, check)
    hitboxes(stage, check)
    shared_planes(stage, check)
    stretched_pictures(stage, check)
    corner(stage, check)


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    scene_check_checks(session, test_agent.check, os.path.abspath(sys.argv[1]))
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

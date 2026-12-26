"""The parts of a story game: locks that answer to a tune, captions, a ride, checkpoints. By
hand first, then the goal bot plays the same level with its own eyes, through build/dai."""
import os

PLAYER = """
function init() { kit.arrive(self); }
function frame() {
    kit.firstPerson(self, { camera: scene.find("Eyes") });
    kit.use(self, { from: scene.find("Eyes") });
    var blown = kit.whistle(self);
    if (blown.note) store.set("run-notes", blown.notes);
    kit.captions(self);
    kit.goal(scene.find("Exit"), "Get out");
    if (kit.distance(self, scene.find("Exit")) < 1.2) game.win("out");
}
"""
GUARD = """
function frame() {
    var e = kit.enemy(self, { target: scene.find("Player"), speed: 1.4, chaseSpeed: 3.4, sight: 9, fov: 100,
                              route: [scene.find("PostNear"), scene.find("PostFar")].map(function (n) { return node.getPos(n); }) });
    if (e.changed && e.state === "chase") kit.sound(self, { radius: 1, caption: "@guard.shouts" });
    if (e.reached) {
        store.set("run-caught", "" + (+(store.get("run-caught") || 0) + 1));
        kit.retry();
    }
}
"""
# The first turn only tightens the chain, the second one opens.
CRANK = """
var turns = 0;
function frame() {
    if (kit.usable(self, { text: "Turn" }) === "used" && ++turns === 2) kit.flag("chain", true);
}
"""
RIDE = """
function frame() {
    kit.ride(self, { stops: [node.getPos(self), [3, 3, -50], [0, 0.6, -56]], speed: 5, seat: [0, 0.3, 0],
                     exit: [0, 0.45, -57], needs: "ticket" });
}
"""


def gate(flag):
    return """
var shut;
function init() { shut = node.getPos(self); }
function frame() { if (kit.flag("%s")) node.setPos(self, shut[0], shut[1] + 3, shut[2]); }
""" % flag


SCRIPTS = {
    "player.js": ("Player", PLAYER),
    "picture.js": ("Picture", 'function frame() { kit.clue(self, { tune: "sls", item: "first tune" }); }'),
    "bell.js": ("Bell", 'function frame() { kit.tuneLock(self, { tune: "sls", needs: "first tune", flag: "bell" }); }'),
    "bell_gate.js": ("BellGate", gate("bell")),
    "crank.js": ("Crank", CRANK),
    "chain_gate.js": ("ChainGate", gate("chain")),
    "checkpoint.js": ("Halfway", 'function frame() { kit.checkpoint(self, scene.find("Player"), 2.5); }'),
    "locker.js": ("LockerNear", 'function frame() { if (kit.hideout(self)) store.set("run-hid", "yes"); }'),
    "locker2.js": ("LockerFar", 'function frame() { if (kit.hideout(self)) store.set("run-hid", "yes"); }'),
    "ticket.js": ("Ticket", 'function frame() { kit.pickup(self, { item: "ticket" }); }'),
    "guard.js": ("Guard", GUARD),
    "car.js": ("Car", RIDE),
}


def write_texts(project):
    folder = os.path.join(project, "assets", "Strings")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "en.daistr"), "w") as f:
        f.write("daidalos-strings 1\nlang en\nname English\n\nguard.shouts   [A shout]\n")


def build_corridor(dai, project, without=()):
    """Three rooms in a row along -Z and a gap that only the ride crosses."""
    dai.ok("project.create", path=project)
    write_texts(project)

    def add(name, position, size=None, **more):
        if name in without:
            return
        if size:
            more["size"] = size
        dai.ok("scene.add", project=project, name=name, position=position, **more)

    add("Floor", [0, -0.5, -22], [8, 1, 44])
    add("Landing", [0, -0.5, -58], [8, 1, 8])
    for x in (-4.1, 4.1):
        add("Side%+d" % x, [x, 1.5, -22], [0.2, 3, 44])
    add("Start", [0, 1.5, 0.1], [8, 3, 0.2])
    add("End", [0, 1.5, -44.1], [8, 3, 0.2])
    for z in (-10, -20):
        for x in (-2.5, 2.5):
            add("Wall%d%+d" % (z, x), [x, 1.5, z], [3, 3, 0.2])
    add("BellGate", [0, 1.5, -10], [2, 3, 0.2], motion="kinematic")
    add("ChainGate", [0, 1.5, -20], [2, 3, 0.2], motion="kinematic")
    add("Bell", [2, 2.6, -9.6], [0.3, 0.3, 0.3])
    add("Picture", [-3.9, 1.6, -5], [0.1, 0.5, 0.4])
    add("Crank", [3.8, 0.6, -15], [0.3, 0.3, 0.3])
    add("LockerNear", [3.6, 0.45, -25], kind="empty")
    add("LockerFar", [3.6, 0.45, -36], kind="empty")
    add("Halfway", [0, 0.45, -21.5], kind="empty")
    add("PostNear", [-2, 0, -27], kind="empty")
    add("PostFar", [-2, 0, -41], kind="empty")
    add("Guard", [-2, 0.6, -41], [0.6, 1.2, 0.6], motion="dynamic")
    add("Ticket", [-3, 0.05, -42], [0.3, 0.1, 0.2])
    add("Car", [3, 0.6, -42.5], [1, 0.4, 1.4], motion="kinematic")
    add("Exit", [0, 0.45, -60], kind="empty")
    add("Player", [0, 0.45, -1.5], [0.5, 0.9, 0.5], motion="dynamic")
    add("Eyes", [0, 1.6, -1.5], kind="camera", tag="MainCamera")
    for path, (node, source) in SCRIPTS.items():
        attach = {} if node in without else {"attach": node}
        dai.ok("script.write", project=project, path=path, source=source, **attach)


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def where(dai, name):
    return dai.ok("state.query", nodes=[name])["nodes"][0]["pos"]


def stand(dai, x, z):
    value(dai, "node.setPos(scene.find('Player'), %f, 0.45, %f)" % (x, z))
    dai.ok("sim.step", ticks=3)


def blow(dai, tune):
    dai.ok("sim.step", ticks=80)
    for note in tune:
        dai.ok("sim.step", ticks=30 if note == "l" else 6, hold=["f"])
        dai.ok("sim.step", ticks=10)


def tune_opens(dai, check):
    stand(dai, 0, -7)
    blow(dai, "lls")
    check(value(dai, "store.get('run-notes')") == "lls", "the notes are heard: %s" % value(dai, "store.get('run-notes')"))
    check(value(dai, "kit.flag('bell')") is False, "the wrong tune is only loud")
    blow(dai, "lsls")
    check(value(dai, "kit.flag('bell')") is True and where(dai, "BellGate")[1] > 4, "the right one opens")
    check(where(dai, "ChainGate")[1] < 2, "and opens nothing else")


def caption_band(dai, png_samples, out_dir):
    """Brightness along the line where captions are."""
    path = os.path.join(out_dir, "captions.png")
    dai.ok("render.shot", out=path, width=640, height=360, ticks=1)
    width, height, pixels = png_samples(path)
    across, line = (width + 3) // 4, int((height - 60 + 10) / 4)
    return [sum(p) for p in pixels[line * across:(line + 1) * across]]


def captions_show(dai, check, png_samples, out_dir):
    def band(code=None):
        dai.ok("sim.step", ticks=200)       # whatever was there is over
        if code:
            value(dai, code)
        return caption_band(dai, png_samples, out_dir)

    def apart(a, b):
        return max(abs(x - y) for x, y in zip(a, b))

    stand(dai, 0, -7)
    nothing, near = band(), band("kit.caption('[A shout]', { at: scene.find('Player'), range: 5 })")
    far, keyed = band("kit.caption('[A shout]', { at: [0, 0, 500], range: 5 })"), band("kit.caption('@guard.shouts')")
    check(apart(near, nothing) > 90, "a caption is on the screen: %s" % apart(near, nothing))
    check(apart(far, nothing) < 30, "not one of something far away: %s" % apart(far, nothing))
    check(apart(near, keyed) < 30, "a key stands for its words: %s" % apart(near, keyed))
    check(apart(band(), nothing) < 30, "and it goes away again")


def retry_comes_back(dai, check):
    stand(dai, 0, -21.5)
    value(dai, "kit.retry()")
    dai.ok("sim.step", ticks=5)
    at = where(dai, "Player")
    check(abs(at[2] + 21.5) < 0.3, "caught: back at the checkpoint: %s" % at)
    check(value(dai, "kit.flag('bell')") is True, "what was solved stays solved")


def by_hand(dai, check, project, png_samples, out_dir):
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=5)
    tune_opens(dai, check)
    captions_show(dai, check, png_samples, out_dir)
    retry_comes_back(dai, check)
    check(dai.ok("state.errors")["errors"] == [], "no script errors in the story kit: %s" % dai.ok("state.errors"))
    dai.ok("sim.stop")


def play(dai, project, **args):
    found = dai.ok("playtest", project=project, styles=["goal"], ticks=9000, **args)
    return found["runs"][0], found["findings"]


def bot_plays(dai, check, project):
    run, findings = play(dai, project)
    check(run["outcome"] == "won" and findings == [], "the bot finds and plays the tune, turns the crank twice, "
          "keeps out of the guard's way and rides: %s %s" % (run, findings))


def bot_reports(dai, check, out_dir, missing, expected):
    project = os.path.join(out_dir, "StoryWithout" + missing)
    build_corridor(dai, project, without=(missing,))
    run, findings = play(dai, project)
    text = " ".join(f["message"] for f in findings if f["kind"] == "unreachable")
    check(run["outcome"] != "won" and expected in text, "without the %s it says so: %s %s" % (missing, run, findings))


def story_checks(dai, check, out_dir, png_samples):
    project = os.path.join(out_dir, "StoryCorridor")
    build_corridor(dai, project)
    by_hand(dai, check, project, png_samples, out_dir)
    bot_plays(dai, check, project)
    bot_reports(dai, check, out_dir, "Picture", "'first tune'")
    bot_reports(dai, check, out_dir, "Ticket", "'ticket'")

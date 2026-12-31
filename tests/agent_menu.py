"""kit.gameMenu: title, pause, settings and going on with an earlier run, driven through build/dai."""
import json
import os

from agent_ui import elements

LEFT_BUTTON = 2     # a bit, as the engine's window counts them

HERO = """
var MENU = { title: "Test", slot: "progress", start: "%s",
             languages: [["en", "English"], ["de", "Deutsch"]] };
function frame() { if (kit.gameMenu(MENU)) return; kit.walk(self, {speed: 4}); }
function paused() { kit.gameMenu(MENU); }
"""


THING = "function frame() { kit.usable(self, {}); }\n"     # runs behind the title too, like a key


def write_texts(project):
    folder = os.path.join(project, "assets", "Strings")
    os.makedirs(folder, exist_ok=True)
    for code in ("de", "en"):
        with open(os.path.join(folder, code + ".daistr"), "w") as f:
            f.write("daidalos-strings 1\nlang %s\nname %s\n\nhello.sound hello_%s\n" % (code, code, code))


def build(dai, project):
    dai.ok("project.create", path=project)
    write_texts(project)
    dai.ok("scene.add", project=project, name="Floor", size=[60, 1, 60], position=[0, -0.5, 0],
           motion="static", color=[0.4, 0.5, 0.4])
    dai.ok("scene.add", project=project, name="Hero", size=[1, 1, 1], position=[0, 0.5, 0],
           motion="dynamic", color=[0.9, 0.3, 0.2])
    dai.ok("scene.add", project=project, name="Thing", size=[0.2, 0.2, 0.2], position=[3, 0.5, 0],
           motion="static", color=[0.9, 0.8, 0.1])
    dai.ok("sim.start", project=project, menu=True)
    scene = dai.ok("script.eval", code="game.scene()")["value"]
    dai.ok("sim.stop")
    with open(os.path.join(project, "assets", "hero.js"), "w") as f:
        f.write(HERO % scene)
    with open(os.path.join(project, "assets", "thing.js"), "w") as f:
        f.write(THING)
    dai.ok("scene.set", project=project, node="Hero", props={"script": "hero.js"})
    dai.ok("scene.set", project=project, node="Thing", props={"script": "thing.js"})


def press(dai, *keys):
    for key in keys:
        dai.ok("sim.step", ticks=1, hold=[key])
        dai.ok("sim.step", ticks=1)


def moved(dai, key):
    """How far the hero gets while `key` is held."""
    def place():
        return dai.ok("state.query", nodes=["Hero"])["nodes"][0]["pos"]
    before = place()
    dai.ok("sim.step", ticks=20, hold=[key])
    after = place()
    return abs(after[0] - before[0]) + abs(after[2] - before[2])


def tick(dai):
    return dai.ok("sim.step", ticks=1)["tick"]


def stored(dai, key):
    value = dai.ok("script.eval", code="store.get('%s')" % key)["value"]
    return None if value is None else json.loads(value)


def title_then_play(dai, check):
    check(tick(dai) == tick(dai) and moved(dai, "a") < 0.01, "a new run stands still behind its title")
    press(dai, "enter")                     # New game
    check(moved(dai, "w") > 0.5, "New game starts the walking")
    check(dai.ok("script.eval", code="game.scene()")["value"], "the run knows its scene after New game")
    usable = dai.ok("script.eval", code="Object.keys(kit.usables()).length")["value"]
    check(usable == 1, "things stay usable after New game: %s" % usable)


def pause_and_settings(dai, check):
    press(dai, "escape")
    check(tick(dai) == tick(dai) and moved(dai, "a") < 0.01, "escape stops the world")
    press(dai, "down", "down", "enter")     # Settings
    press(dai, "down", "left")              # picture: high -> medium
    check(stored(dai, "settings")["quality"] == "medium", "a chosen setting is written down")
    press(dai, "up", "right")
    check(stored(dai, "settings")["language"] == "de", "the language can be changed")
    press(dai, "escape", "escape")
    check(moved(dai, "a") > 0.5, "walking again after the pause")


def clicked_with_the_mouse(dai, check):
    """A test has only movements of the mouse: they begin in the middle of the picture."""
    press(dai, "escape")
    x, y, wide, high = elements(dai.ok("ui.dump", width=1920, height=1080))["resume"]["rect"]
    dai.ok("sim.step", ticks=1, mouse=[x + wide / 2 - 960, y + high / 2 - 540, 0])
    dai.ok("sim.step", ticks=1, mouse=[0, 0, LEFT_BUTTON])
    dai.ok("sim.step", ticks=2, mouse=[0, 0, 0])
    check(dai.ok("script.eval", code="game.paused()")["value"] is False, "a click on Resume goes on playing")


def flags_are_kept(dai, check):
    """What the story remembers is written down while playing, not only at a checkpoint."""
    dai.ok("sim.step", ticks=90)
    dai.ok("script.eval", code="kit.flag('showered', true)")
    dai.ok("sim.step", ticks=90)
    check("showered" in stored(dai, "progress").get("run-flags", ""), "a flag reaches the kept run by itself")


def leave_and_continue(dai, check):
    dai.ok("sim.step", ticks=90)            # long enough for the autosave
    press(dai, "escape", "down", "down", "down", "enter")   # Back to the title
    check(moved(dai, "a") < 0.01, "back at the title")
    check(stored(dai, "progress") is not None, "the run was kept")
    press(dai, "enter")                     # Continue
    check(moved(dai, "d") > 0.5, "Continue goes on playing")


def foreign_save(dai, check):
    """A run in a scene this game does not have is no run to go on with."""
    before = dai.ok("script.eval", code="kit.flag('mine', true); game.keep('mine'); game.scene()")["value"]
    dai.ok("script.eval", code="store.set('foreign', JSON.stringify({'run-scene': 'scenes/nowhere.daidalos', 'run-flags': '{}'}))")
    taken = dai.ok("script.eval", code="[game.kept('mine'), game.kept('foreign'), game.recall('foreign'), game.kept('none')].join()")["value"]
    check(taken == "true,false,false,false", "only a run of this game can be taken up: %s" % taken)
    after = dai.ok("script.eval", code="kit.flag('mine') && game.scene()")["value"]
    check(after == before, "a refused run leaves the one being played alone: %s" % after)


TITLE_CAMERA = """
var turns = 0;
function frame() { turns++; kit.share("scene-turns", turns); kit.gameMenu(MENU); }
function paused() { kit.gameMenu(MENU); }
"""


def live_title(dai, check, out_dir):
    """With `titleScene` the title lies over a scene of its own, which goes on moving."""
    project = os.path.join(out_dir, "LiveTitle")
    build(dai, project)
    dai.ok("sim.start", project=project, menu=True)
    start = dai.ok("script.eval", code="game.scene()")["value"]
    dai.ok("sim.stop")
    title = "scenes/title.daidalos"
    menu = HERO.split("\n")[1] % start + "\n" + HERO.split("\n")[2]
    menu = menu.replace('start: "%s",' % start, 'start: "%s", titleScene: "%s",' % (start, title))
    for name, body in (("hero.js", menu + "\nfunction frame() { if (kit.gameMenu(MENU)) return; kit.walk(self, {speed: 4}); }\nfunction paused() { kit.gameMenu(MENU); }\n"), ("view.js", menu + TITLE_CAMERA)):
        with open(os.path.join(project, "assets", name), "w") as f:
            f.write(body)
    dai.ok("scene.create", project=project, scene=title)
    dai.ok("scene.add", project=project, scene=title, name="View", kind="empty", position=[0, 2, 0])
    dai.ok("scene.set", project=project, scene=title, node="View", props={"script": "view.js"})
    dai.ok("sim.start", project=project, scene=title, menu=True)
    dai.ok("sim.step", ticks=30)
    turns = dai.ok("script.eval", code="kit.shared('scene-turns', 0)")["value"]
    check(turns > 20, "the scene behind the title goes on moving: %s ticks" % turns)
    press(dai, "enter")
    dai.ok("sim.step", ticks=5)
    here = dai.ok("script.eval", code="game.scene()")["value"]
    check(here == start, "New game leads from the title into the first scene: %s" % here)
    dai.ok("sim.stop")


def spoken_in_the_language(dai, check):
    dai.ok("script.eval", code="game.language('de'); kit.say('@hello')")
    dai.ok("sim.step", ticks=1)
    names = [event["a"] for event in dai.ok("state.events", kind="audio")["events"]]
    check(names[-1:] == ["hello_de"], "a spoken line has the recording of the language: %s" % names)


def menu_checks(dai, check, out_dir):
    project = os.path.join(out_dir, "Menu")
    build(dai, project)
    dai.ok("sim.start", project=project, menu=True)
    title_then_play(dai, check)
    pause_and_settings(dai, check)
    clicked_with_the_mouse(dai, check)
    flags_are_kept(dai, check)
    leave_and_continue(dai, check)
    foreign_save(dai, check)
    spoken_in_the_language(dai, check)
    check(dai.ok("state.errors")["errors"] == [], "no script errors in the menu")
    dai.ok("sim.stop")
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", project=project, ticks=2)
    check(dai.ok("script.eval", code="game.paused()")["value"] is False, "without menu=true a run plays at once")
    dai.ok("sim.stop")
    live_title(dai, check, out_dir)

"""Texts and settings of a project count in every way it is run: as a folder
(render.shot, sim) and exported. A folder used to show "@title" for the title."""
import os

TABLES = {"de": "Punkte", "en": "Score"}


def write_project(dai, project, words, language):
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Title", kind="empty",
           props={"text.value": words, "text.size": 40, "text.enabled": 1})
    dai.ok("scene.add", project=project, name="Ball", kind="sphere", size=[1, 1, 1], position=[0, 5, 0], motion="dynamic")
    strings = os.path.join(project, "assets", "Strings")
    os.makedirs(strings, exist_ok=True)
    for code, title in TABLES.items():
        with open(os.path.join(strings, code + ".daistr"), "w", encoding="utf-8") as f:
            f.write("daidalos-strings 1\nlang %s\nname %s\n\ntitle %s\n" % (code, code, title))
    os.makedirs(os.path.join(project, "settings"), exist_ok=True)
    with open(os.path.join(project, "settings", "project.txt"), "w", encoding="utf-8") as f:
        f.write("daidalos-project-settings 1\n" + ("language %s\n" % language if language else "") + "gravity 0 2 0\n")


FIELDS_JS = """let speed = 1;
let greeting = "none";
let loud = false;
const FIXED = 3;
var kept = [];
function check(limit) { return limit; }
function init() { store.set("run-fields", JSON.stringify([speed, greeting, loud, FIXED, params.speed, params.check && check(4), kept.length])); }
"""


def field_checks(dai, check, tmp):
    """`thing.js{speed=2.5}` on a node lands in the variable the behaviour declares."""
    project = os.path.join(tmp, "Fields")
    dai.ok("project.create", path=project)
    dai.ok("script.write", project=project, path="thing.js", source=FIELDS_JS)
    dai.ok("scene.add", project=project, name="Thing", kind="empty",
           script="thing.js{speed=2.5,greeting=good morning,loud=true,FIXED=9,check=true,kept=7}")
    dai.ok("sim.start", project=project)
    seen = dai.ok("script.eval", code="kit.shared('run-fields', null)")["value"]
    check(seen == [2.5, "good morning", True, 3, 2.5, 4, 0], "fields reach their variables, everything else of the name stays: %s" % seen)
    dai.ok("sim.stop")


def text_checks(dai, check, tmp):
    field_checks(dai, check, tmp)

    def picture(name, words, language):
        project, out = os.path.join(tmp, "Texts-" + name), os.path.join(tmp, "texts-%s.png" % name)
        write_project(dai, project, words, language)
        dai.ok("render.shot", project=project, out=out, width=320, height=180)
        with open(out, "rb") as f:
            return f.read()

    german = picture("de", "@title", "de")
    check(german == picture("plain-de", "Punkte", "de"), "a text shows the words behind its key")
    english = picture("en", "@title", "en")
    check(english == picture("plain-en", "Score", "en"), "in the project's language")
    check(german != english, "and the languages differ")
    check(picture("none", "@title", "") == german, "a project without a language shows its first table")

    project = os.path.join(tmp, "Texts-de")
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=60)
    height = dai.ok("state.query", nodes=["Ball"])["nodes"][0]["pos"][1]
    check(height > 5.5, "the project's gravity holds without an export: %s" % height)
    dai.ok("sim.stop")

    game = os.path.join(tmp, "texts-game")
    dai.ok("export", project=project, out=game)
    with open(game, "rb") as f:
        check(b"gravity 0 2 0\nlanguage de\n" in f.read(), "the exported game starts with the same settings")

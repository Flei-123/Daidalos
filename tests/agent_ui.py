"""The one UI and its languages through build/dai: ui.dump, ui.click, ui.nav, replays, loc.*."""
import os
import subprocess
import sys

PANEL_JS = """function frame() {
    let a = ui.show(ui.column({ id: "panel", anchor: "center" }, [
        ui.text({ text: "@panel.title", class: "h1" }),
        ui.button({ id: "add", text: "@panel.add", autofocus: true }),
        ui.button({ id: "off", text: "@panel.off", disabled: true }),
        ui.text({ text: "@panel.coins", args: { count: 2 } }),
    ]));
    if (a.clicked("add")) state.count = (state.count || 0) + 1;
    kit.share("ui-count", state.count || 0);
}
"""

TABLE = """daidalos-strings 1
lang %(code)s
name %(code)s

panel.title %(title)s
panel.add %(add)s
panel.off %(off)s
panel.coins.one {count} %(one)s
panel.coins.other {count} %(other)s
"""

WORDS = {"en": dict(code="en", title="Counter", add="Add", off="Off", one="coin", other="coins"),  # english: ok (German test data)
         "de": dict(code="de", title="Zähler", add="Dazu", off="Aus", one="Münze", other="Münzen")}


def build(dai, project):
    dai.ok("project.create", path=project)
    folder = os.path.join(project, "assets", "Strings")
    os.makedirs(folder, exist_ok=True)
    for code, words in WORDS.items():
        with open(os.path.join(folder, code + ".daistr"), "w", encoding="utf-8") as f:
            f.write(TABLE % words)
    dai.ok("scene.add", project=project, name="Box", size=[1, 1, 1], position=[0, 0.5, 0], motion="static")
    dai.ok("script.write", project=project, path="panel.js", attach="Box", source=PANEL_JS)


def elements(answer):
    return {e["id"]: e for e in answer["elements"] if e["id"]}


def count(dai):
    return dai.ok("script.eval", code="kit.shared('ui-count', 0)")["value"]


def operate(dai, check, project):
    found = elements(dai.ok("ui.dump", project=project, width=1280, height=720))
    check(set(found) >= {"panel", "add", "off"}, "ui.dump lists the elements: %s" % sorted(found))
    add = found["add"]
    check(add["role"] == "button" and add["focused"] and not add["clipped"], "the first button: %s" % add)
    check(not found["off"]["enabled"], "a disabled button says so")
    wide = elements(dai.ok("ui.dump", width=3840, height=2160))["add"]["rect"]
    check(abs(wide[3] - 3 * add["rect"][3]) <= 3, "a bigger picture scales the UI: %s %s" % (add["rect"], wide))
    dai.ok("ui.click", id="add")
    dai.ok("sim.step", ticks=2)
    check(count(dai) == 1, "ui.click reaches the script: %s" % count(dai))
    dai.ok("ui.nav", press="accept")
    dai.ok("sim.step", ticks=2)
    check(count(dai) == 2, "accept presses the focused button: %s" % count(dai))
    dai.error("E_CHECK_FAILED", "ui.click", id="off")
    dai.error("E_CHECK_FAILED", "ui.click", id="nobody")


def replayed(dai, check):
    now = dai.ok("sim.step", ticks=1)["tick"]
    before = count(dai)
    dai.ok("sim.seek", tick=0)
    # nothing is asked in between: script.eval is recorded itself and would cut off what follows
    dai.ok("sim.seek", tick=now)
    check(count(dai) == before, "the recorded actions play the clicks again: %s, not %s" % (count(dai), before))


def languages(dai, check, project):
    check(dai.ok("loc.check", project=project)["findings"] == [], "complete tables have no findings")
    with open(os.path.join(project, "assets", "Strings", "de.daistr"), "a", encoding="utf-8") as f:
        f.write("panel.only nur hier\n")
    with open(os.path.join(project, "assets", "hard.js"), "w") as f:
        f.write('function frame() { kit.note("Plain words"); kit.note("@panel.gone"); }\n')
    kinds = {f["kind"] for f in dai.ok("loc.check", project=project)["findings"]}
    check(kinds >= {"hardcoded", "missing", "unused"}, "loc.check names what is wrong: %s" % kinds)
    os.remove(os.path.join(project, "assets", "hard.js"))
    written = dai.ok("loc.pseudo", project=project)["file"]
    with open(written, encoding="utf-8") as f:
        check("{count}" in f.read(), "the pseudo language keeps placeholders")
    fit = dai.ok("loc.fit", project=project)
    check(fit["overflow"] == [] and fit["missing_glyphs"] == [], "every language fits: %s" % fit)


def app_windows(dai, check, tmp):
    example = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples", "app_windows", "build.py")
    project = os.path.join(tmp, "Desk")
    built = subprocess.run([sys.executable, example, project], capture_output=True, text=True)
    check(built.returncode == 0, "the app window example builds: %s" % built.stderr)
    dai.ok("sim.start", project=project, scene="scenes/desk.daidalos")
    dai.ok("sim.step", ticks=240)
    found = elements(dai.ok("ui.dump"))
    check(set(found) >= {"mail", "download"}, "both windows are on the monitor: %s" % sorted(found))
    check(not any(e["clipped"] for e in found.values()), "no window is cut off: %s" % found)
    dai.ok("sim.stop")


def ui_checks(dai, check, tmp):
    project = os.path.join(tmp, "Ui")
    build(dai, project)
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=2)
    operate(dai, check, project)
    replayed(dai, check)
    dai.ok("sim.stop")
    languages(dai, check, project)
    app_windows(dai, check, tmp)

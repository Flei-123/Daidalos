#!/usr/bin/env python3
"""End to end: an agent builds a playable scene from nothing with build/dai
only, plays it with scripted input, looks at it, replays it and ships it.

    python3 tests/test_agent.py [path/to/dai]      prints "N passed, M failed"
"""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import zlib

from agent_area_lamp import area_lamp_checks
from agent_bot import bot_checks
from agent_decals import decal_checks
from agent_depth import depth_checks
from agent_enemy import enemy_checks
from agent_figures import figure_checks
from agent_film import film_checks
from agent_noslide import noslide_checks
from agent_fire import fire_checks
from agent_first_person import first_person_checks
from agent_gamepad import gamepad_checks
from agent_history import history_checks
from agent_kit import kit_checks
from agent_menu import menu_checks
from agent_land import land_checks
from agent_light import light_checks
from agent_models import FLAPPER, model_checks
from agent_motion import motion_checks
from agent_secondary import secondary_checks
from agent_tentacle import tentacle_checks
from agent_moving import moving_checks
from agent_scene_kit import scene_kit_checks
from agent_screens import screen_checks
from agent_mirrors import mirror_checks
from agent_nav import nav_checks
from agent_cutscene import cutscene_checks
from agent_people import people_checks
from agent_power import power_checks
from agent_occlusion import occlusion_checks
from agent_parts import parts_checks
from agent_rays import rays_checks
from agent_scene_check import scene_check_checks
from agent_scene_memory import scene_memory_checks
from agent_loading import loading_checks
from agent_loading_gaps import gap_checks
from agent_sea import sea_checks
from agent_diving import diving_checks
from agent_swim import swim_checks
from agent_seams import seam_checks
from agent_scene_change import scene_change_checks
from agent_slime import slime_checks
from agent_sound import sound_checks
from agent_sound_events import sound_event_checks
from agent_story import story_checks
from agent_texts import text_checks
from agent_ui import ui_checks
from agent_tools import tool_checks
from agent_use import use_checks
from agent_coop import coop_checks
from agent_destruction import destruction_checks
from agent_effects import effect_checks
from agent_cad import cad_checks
from agent_vehicle import vehicle_checks
from agent_voice import voice_checks
from agent_warm import warm_checks

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DAI = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "dai"))
RUNTIME = os.path.join(os.path.dirname(DAI), "daidalos_runtime")

PLAYER_JS = """var speed = 4;
function init() { print("player ready"); }
function frame() {
    var v = self.velocity;
    var x = (input.key("d") ? 1 : 0) - (input.key("a") ? 1 : 0);
    self.velocity = [x * speed, v[1], 0];
}
"""

passed = failed = 0


COUNTING = threading.Lock()              # park_check plays side by side


def check(ok, what):
    global passed, failed
    with COUNTING:
        if ok:
            passed += 1
        else:
            failed += 1
            print("  FAIL %s" % what)
    return ok


class Dai:
    def __init__(self):
        self.p = subprocess.Popen([DAI, "serve"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

    def raw(self, cmd, **args):
        self.p.stdin.write(json.dumps({"cmd": cmd, "args": args}) + "\n")
        self.p.stdin.flush()
        return json.loads(self.p.stdout.readline())

    def ok(self, cmd, **args):
        answer = self.raw(cmd, **args)
        check(answer["ok"], "%s -> %s" % (cmd, answer.get("error")))
        return answer.get("data", {})

    def error(self, code, cmd, **args):
        answer = self.raw(cmd, **args)
        got = (answer.get("error") or {}).get("code")
        check(got == code, "%s should fail with %s, got %s" % (cmd, code, got))

    def close(self):
        self.p.stdin.close()
        check(self.p.wait(timeout=60) == 0, "serve exits cleanly")


def paeth(left, up, corner):
    guess = left + up - corner
    return min((left, up, corner), key=lambda v: abs(guess - v))


def unfiltered(kind, row, above, channels):
    """One PNG row with its prediction (0 none, 1 sub, 2 up, 3 average, 4 Paeth) undone."""
    if kind == 0:
        return row
    if kind == 2:
        return bytearray((v + up) & 255 for v, up in zip(row, above))
    for i, up in enumerate(above):
        left, corner = (row[i - channels], above[i - channels]) if i >= channels else (0, 0)
        row[i] = (row[i] + (left if kind == 1 else (left + up) // 2 if kind == 3 else paeth(left, up, corner))) & 255
    return row


def png_samples(path, step=4):
    """Width, height and every step-th pixel both ways of an 8 bit RGB(A) PNG."""
    with open(path, "rb") as f:
        data = f.read()
    at, idat, width, height, channels = 8, b"", 0, 0, 3
    while at < len(data):
        length, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + length]
        if kind == b"IHDR":
            width, height = struct.unpack(">II", body[:8])
            channels = 4 if body[9] == 6 else 3
        if kind == b"IDAT":
            idat += body
        at += 12 + length
    raw = zlib.decompress(idat)
    stride = width * channels + 1
    pixels, row = [], bytearray(stride - 1)
    for y in range(height):
        row = unfiltered(raw[y * stride], bytearray(raw[y * stride + 1:(y + 1) * stride]), row, channels)
        if y % step == 0:
            pixels += [bytes(row[x:x + channels]) for x in range(0, len(row) - channels, channels * step)]
    return width, height, pixels


def png_pixels(path):
    """Width, height and the number of distinct colours."""
    width, height, pixels = png_samples(path)
    return width, height, len(set(pixels))


def mean_colour(path):
    pixels = png_samples(path)[2]
    return [sum(p[i] for p in pixels) / len(pixels) for i in range(3)]


def build_scene(dai, project):
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Floor", size=[20, 1, 20], position=[0, -0.5, 0],
           motion="static", color=[0.4, 0.5, 0.4])
    dai.ok("scene.add", project=project, name="Player", size=[1, 1, 1], position=[0, 0.5, 0],
           motion="dynamic", color=[0.9, 0.3, 0.2])
    dai.ok("scene.add", project=project, name="Ball", kind="sphere", size=[1, 1, 1],
           position=[-3, 4, 0], motion="dynamic", props={"rigidbody.restitution": 0.5})
    dai.ok("scene.add", project=project, name="Camera", kind="camera", position=[0, 6, 12],
           look_at=[0, 0, 0])
    dai.ok("scene.add", project=project, name="Sun", kind="light", light="sun",
           look_at=[3, 8, 5], intensity=1.2)
    dai.ok("script.write", project=project, path="player.js", source=PLAYER_JS, attach="Player")
    nodes = dai.ok("scene.inspect", project=project)["nodes"]
    check(len(nodes) == 5, "five nodes in the scene, got %d" % len(nodes))


def player_x(dai):
    return dai.ok("state.query", nodes=["Player"])["nodes"][0]["pos"]


def play(dai, project, shots):
    dai.ok("sim.start", project=project, seed=7)
    dai.ok("sim.step", ticks=60)
    start = player_x(dai)
    check(abs(start[0]) < 0.05 and 0.3 < start[1] < 0.7, "player rests on the floor: %s" % start)
    dai.ok("sim.step", ticks=60, hold=["d"])
    moved = player_x(dai)
    check(moved[0] > 2.0, "holding d moved the player right: %s" % moved)
    value = dai.ok("script.eval", code="scene.find('Player').position.x")["value"]
    check(abs(value - moved[0]) < 0.01, "script.eval sees the same position: %s" % value)
    events = dai.ok("state.events", kind="contact")
    check(any("Ball" in (e["a"], e["b"]) for e in events["events"]), "the ball hit something")
    check(dai.ok("state.errors")["errors"] == [], "no script errors")

    shot = os.path.join(shots, "shot.png")
    dai.ok("render.shot", out=shot, width=320, height=180)
    w, h, colours = png_pixels(shot)
    check((w, h) == (320, 180) and colours > 8, "shot is a picture: %dx%d, %d colours" % (w, h, colours))

    sheet = os.path.join(shots, "sheet.png")
    dai.ok("sim.start", project=project)
    dai.ok("render.sheet", out=sheet, ticks=[0, 20, 40], columns=3, width=160, height=90,
           camera="fit", hold=["a"])
    w, h, colours = png_pixels(sheet)
    check((w, h) == (480, 90) and colours > 8, "sheet has three tiles: %dx%d" % (w, h))
    perf = dai.ok("perf", ticks=10)
    check(perf["triangles"] > 0 and perf["draw_calls"] > 0 and perf["memory_mb"] > 1,
          "perf reports numbers: %s" % perf)
    check(perf["gpu_ms"] < 0 or perf["gpu_pass_ms"].get("scene", 0) > 0, "perf names the passes: %s" % perf)


def render_effects(dai, project, shots):
    """Scene file, fx.set() and the effects argument reach the renderer, in that order."""
    dai.ok("sim.start", project=project)

    def shot(name, **args):
        path = os.path.join(shots, name + ".png")
        dai.ok("render.shot", out=path, width=160, height=90, **args)
        with open(path, "rb") as f:
            return f.read()

    plain = shot("plain")
    occluded = shot("occluded", effects="occlusion=gtao reflections=off spot_shadows=off antialias=off")
    check(occluded != plain, "the effects argument changes the picture")
    check(shot("plain_again") == plain, "the effects argument lasts for one call")
    dai.error("E_BAD_PARAM", "render.shot", out=os.path.join(shots, "bad.png"), effects="occlusion=lots")

    dai.ok("script.eval", code="fx.set({occlusion: 'gtao', reflections: false, spot_shadows: false, antialias: 'off'})")
    check(shot("scripted") == occluded, "fx.set draws the same picture as the argument")
    check(shot("overruled", effects="enabled=off") == plain, "the argument overrules fx.set")
    refused = dai.ok("script.eval", code="try { fx.set({occlusion: 'lots'}); 'taken' } catch (e) { 'refused' }")
    check(refused["value"] == "refused", "fx.set refuses an unknown value: %s" % refused)
    dai.ok("script.eval", code="fx.off()")
    check(shot("off_again") == plain, "fx.off ends what fx.set began")

    dai.error("E_BAD_PARAM", "scene.set", project=project, node="Camera", props={"camera.effects": "occlusion=lots"})
    text = "occlusion=gtao reflections=off spot_shadows=off antialias=off"
    dai.ok("scene.set", project=project, node="Camera", props={"camera.effects": text})
    camera = dai.ok("scene.inspect", project=project, name="Camera", detail=True)["nodes"][0]
    check(camera.get("effects") == text, "the scene keeps the camera's effects: %s" % camera)
    dai.ok("sim.start", project=project)
    check(shot("from_scene") == occluded, "the scene file draws the same picture as the argument")
    dai.ok("scene.set", project=project, node="Camera", props={"camera.effects": ""})


def failures(dai, project):
    dai.error("E_UNKNOWN_COMMAND", "scene.explode")
    dai.error("E_BAD_PARAM", "sim.step", ticks="many")
    dai.error("E_NOT_FOUND", "scene.set", project=project, node="Nobody", position=[0, 0, 0])
    dai.error("E_BAD_PARAM", "scene.set", project=project, node="Player", props={"no.such": 1})
    dai.error("E_PROJECT", "sim.start", project="/nonexistent")
    dai.ok("script.write", project=project, path="broken.js", attach="Ball",
           source="function frame() {\n    missing();\n}\n")
    errors = dai.ok("sim.step", project=project, ticks=2)["errors"]
    check(len(errors) == 1 and errors[0].get("line") == 2 and errors[0].get("file") == "broken.js",
          "script error names file and line, once: %s" % errors)
    dai.ok("scene.set", project=project, node="Ball", script="")


def project_checks(dai, project):
    os.makedirs(os.path.join(project, "checks"))
    steps = [{"cmd": "sim.step", "args": {"ticks": 30, "hold": ["d"]}},
             {"cmd": "state.query", "args": {"nodes": ["Player"]},
              "expect": {"nodes.0.pos.0": {"gt": 1.0}}}]
    with open(os.path.join(project, "checks", "walk.json"), "w") as f:
        json.dump({"steps": steps}, f)
    check(dai.ok("check", project=project) == {"passed": 1, "failed": 0}, "project check passes")
    steps[1]["expect"] = {"nodes.0.pos.0": {"gt": 100}}
    with open(os.path.join(project, "checks", "walk.json"), "w") as f:
        json.dump({"steps": steps}, f)
    dai.error("E_CHECK_FAILED", "check", project=project)


def ship(dai, project, out_dir):
    game = os.path.join(out_dir, "game")
    raw = os.path.join(project, "assets", "raw", "deeper")
    os.makedirs(raw)
    for path, text in ((os.path.join(raw, "take.txt"), "only for making it"), (os.path.join(raw, os.pardir, ".noexport"), "")):
        with open(path, "w") as f:
            f.write(text)
    check(dai.ok("export", project=project, out=game).get("bytes", 0) > 100000, "export wrote a binary")
    with open(game, "rb") as f:
        check(b"take.txt" not in f.read(), "a folder with .noexport stays out of the game")
    run = subprocess.run([game, "--headless", "30", "--save-dir", os.path.join(out_dir, "saves")],
                         capture_output=True, text=True, timeout=120, cwd=out_dir)
    check(run.returncode == 0 and "scripts: 1 running" in run.stdout
          and "headless run finished" in run.stdout, "the exported game runs: %s" % run.stdout[-400:])


def foreign_shaders(dai, project, out_dir):
    """A `shaders` folder of another version beside a game once turned it black: it is not to be read."""
    game, folder = os.path.join(out_dir, "shaded_game"), os.path.join(out_dir, "beside")
    dai.ok("export", project=project, out=game)
    env = {name: value for name, value in os.environ.items() if name != "DAI_SHADER_DIR"}

    def look(shot):
        path = os.path.join(out_dir, shot)
        subprocess.run([game, "--headless", "5", "--shot", path, "--save-dir", os.path.join(out_dir, "shaded")],
                       capture_output=True, timeout=240, cwd=folder, env=env)
        return mean_colour(path) if os.path.exists(path) else None

    os.makedirs(folder)
    alone = look("alone.png")
    os.makedirs(os.path.join(folder, "shaders"))
    shutil.copy(os.path.join(ROOT, "shaders", "sky.frag.spv"), os.path.join(folder, "shaders", "mesh.frag.spv"))
    beside = look("beside.png")
    check(alone and beside == alone, "a game draws with its own shaders: %s, %s" % (alone, beside))


def start_scene(dai, out_dir):
    """A game never leaves with an empty scene to start with, and starts with the one it was told."""
    path, game = os.path.join(out_dir, "starts"), os.path.join(out_dir, "starts_game")
    dai.ok("project.create", path=path)
    dai.ok("scene.create", project=path, scene="scenes/first.daidalos")
    dai.ok("scene.add", project=path, scene="scenes/first.daidalos", name="Floor", size=[4, 1, 4])
    refused = dai.raw("export", project=path, out=game).get("error") or {}
    check(refused.get("code") == "E_SCENE" and "project.set" in refused["message"], "an empty start says what to do: %s" % refused)
    dai.error("E_SCENE", "project.set", project=path, scene="scenes/nowhere.daidalos")
    dai.error("E_BAD_PARAM", "project.set", project=path, title="")
    dai.ok("project.set", project=path, scene="scenes/first.daidalos", title="First Steps")
    info = dai.ok("project.info", project=path)
    check((info["title"], info["start_scene"], info["nodes"]) == ("First Steps", "scenes/first.daidalos", 1), "told: %s" % info)
    check(dai.ok("export", project=path, out=game)["start_scene"] == "scenes/first.daidalos", "export names the start")
    run = subprocess.run([game, "--headless", "2"], capture_output=True, text=True, timeout=120, cwd=out_dir)
    check("scene 'scenes/first.daidalos': 1 nodes" in run.stdout and "First Steps" in run.stdout,
          "the game starts there: %s" % run.stdout[-400:])


def saves_of_two_games(dai, project, out_dir):
    """Exports lying side by side each keep their saves in a folder of their own."""
    folder = os.path.join(out_dir, "downloads")
    os.makedirs(folder)
    for title in ("First Game", "Second"):
        dai.ok("project.set", project=project, title=title)
        game = os.path.join(folder, title)
        dai.ok("export", project=project, out=game)
        run = subprocess.run([game, "--headless", "2"], capture_output=True, text=True, timeout=120, cwd=out_dir)
        place = "downloads/saves/" + title.lower().replace(" ", "-")
        check(place in run.stdout, "%s saves into its own folder: %s" % (title, run.stdout[-300:]))


def textures(dai, out_dir):
    assets = os.path.join(out_dir, "surfaces", "assets")
    os.makedirs(assets)
    names = [t["name"] for t in dai.ok("texture.templates")["templates"]]
    types = [n["type"] for n in dai.ok("texture.nodes")["nodes"]]
    check("bark" in names and "scales" in types, "templates and nodes are listed: %s %s" % (names, types))
    graph, material = os.path.join(assets, "trunk.daitex"), os.path.join(assets, "trunk.daimat")
    dai.ok("texture.new", template="bark", out=graph)
    dai.error("E_NOT_FOUND", "texture.new", template="marble", out=graph)
    baked = dai.ok("texture.bake", texture=graph, resolution=64, material=material)
    again = dai.ok("texture.bake", texture="bark", resolution=64, out=os.path.join(out_dir, "loose.daitex"))
    check(baked["digest"] == again["digest"] and baked["warnings"] == [] and len(baked["maps"]) == 3
          and all(os.path.isfile(path) for path in baked["maps"]), "texture.bake writes the maps: %s" % baked)
    kept = dai.ok("texture.bake", texture=graph, resolution=64)
    os.remove(baked["maps"][1])
    repaired = dai.ok("texture.bake", texture=graph, resolution=64)
    larger = dai.ok("texture.bake", texture=graph, resolution=128)
    check([baked["baked"], kept["baked"], repaired["baked"], larger["baked"]] == [True, False, True, True]
          and kept["digest"] == repaired["digest"] == baked["digest"] != larger["digest"],
          "maps are baked again only when they are missing or out of date: %s" % kept)
    with open(material) as f:
        text = f.read()
    check("base_color_map trunk_basecolor.png" in text and "triplanar 1" in text, "the material wears them: %s" % text)
    grain = dai.ok("texture.bake", texture="grit", resolution=64, material=material, out=os.path.join(assets, "grain.daitex"))
    with open(material) as f:
        joined = f.read()
    check(len(grain["maps"]) == 1 and "detail_map grain_detail.png" in joined and "detail_repeat" in joined
          and "base_color_map trunk_basecolor.png" in joined, "a detail map joins the material: %s" % joined)
    dai.error("E_BAD_PARAM", "texture.bake", texture="grit", resolution=64, out=os.path.join(assets, "grain.daitex"),
              material=os.path.join(assets, "nobody.daimat"))
    sign = os.path.join(assets, "sign.daitex")
    with open(sign, "w") as f:
        json.dump({"daitex": 1, "nodes": [{"id": "sign", "type": "image", "file": "trunk_basecolor.png"}],
                   "out": {"base_color": "sign"}}, f)
    check(dai.ok("texture.bake", texture=sign, resolution=64)["warnings"] == [], "a picture beside the graph is read")
    dai.error("E_BAD_PARAM", "texture.bake", texture="bark", resolution=64, material=material,
              out=os.path.join(out_dir, "outside.daitex"))
    dai.error("E_BAD_PARAM", "texture.bake", texture="bark")
    dai.error("E_BAD_PARAM", "texture.render", texture="bark", resolution=4, out=graph)
    picture = os.path.join(out_dir, "trunk.png")
    dai.ok("texture.render", texture=graph, resolution=64, out=picture, width=96, height=48)
    width, height, colours = png_pixels(picture)
    check((width, height) == (96, 48) and colours > 100, "texture.render: %dx%d, %d colours" % (width, height, colours))


def asset_library(dai, out_dir):
    """What needs no net: tests/test_assetlib.cpp plays the sources themselves."""
    project = os.path.join(out_dir, "library")
    dai.ok("project.create", path=project)
    sources = dai.ok("asset.sources")["sources"]
    check(sources and all(s["licence"] and s["licence_url"].startswith("https://") for s in sources),
          "every source names its licence and where it says so: %s" % sources)
    dai.error("E_NOT_FOUND", "asset.search", source="nowhere", words="road")
    dai.error("E_BAD_PARAM", "asset.search", source="ambientcg", words="dusk", kind="sky")
    dai.error("E_BAD_PARAM", "asset.import", project=project, source="polyhaven", id="road", resolution=3)
    dai.error("E_IO", "asset.import", project=project, source="polyhaven", id="../road")
    check(dai.ok("asset.restore", project=project)["restored"] == [], "an empty list restores nothing")
    os.makedirs(os.path.join(project, "assets", "library", "polyhaven", "stray"))
    listed = dai.ok("asset.licences", project=project)
    check(listed["assets"] == [] and listed["unlisted"] == ["assets/library/polyhaven/stray"],
          "a folder without a licence is reported: %s" % listed)


def command_line_and_mcp(project, out_dir):
    recipe, glb = os.path.join(out_dir, "mcp.json"), os.path.join(out_dir, "mcp.glb")
    with open(recipe, "w") as f:
        json.dump(FLAPPER, f)
    one = subprocess.run([DAI, "scene.inspect", "project=" + project, "name=Play"],
                         capture_output=True, text=True, timeout=120)
    data = json.loads(one.stdout)
    check(one.returncode == 0 and data["data"]["nodes"][0]["name"] == "Player", "one-shot CLI call")
    shot = os.path.join(out_dir, "mcp.png")
    requests = [{"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}},
                {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
                {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {
                    "name": "render_shot",
                    "arguments": {"project": project, "out": shot, "width": 160, "height": 90}}},
                {"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {
                    "name": "model_build", "arguments": {"recipe": recipe, "out": glb}}},
                {"jsonrpc": "2.0", "id": 5, "method": "tools/call", "params": {
                    "name": "model_check", "arguments": {"model": glb}}},
                {"jsonrpc": "2.0", "id": 6, "method": "tools/call", "params": {
                    "name": "model_render",
                    "arguments": {"model": glb, "out": shot, "width": 96, "height": 72}}}]
    mcp = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "dai_mcp.py")],
                         input="".join(json.dumps(r) + "\n" for r in requests),
                         capture_output=True, text=True, timeout=180, env=dict(os.environ, DAI_BIN=DAI))
    answers = {a["id"]: a for a in map(json.loads, mcp.stdout.splitlines())}
    names = [t["name"] for t in answers[2]["result"]["tools"]]
    check("scene_add" in names and "render_sheet" in names, "MCP lists the registry's commands")
    kinds = [c["type"] for c in answers[3]["result"]["content"]]
    check(kinds == ["text", "image"], "MCP returns the picture itself: %s" % kinds)
    for call, name in ((4, "model.build"), (5, "model.check"), (6, "model.render")):
        check(not answers[call]["result"].get("isError"), "%s over MCP: %s" % (name, answers[call]["result"]))


def main():
    if not os.path.exists(DAI):
        print("test_agent: %s is missing -- run ./build.sh\n0 passed, 1 failed" % DAI)
        return 1
    with tempfile.TemporaryDirectory(prefix="dai-agent-") as tmp:
        project = os.path.join(tmp, "Tiny")
        dai = Dai()
        build_scene(dai, project)
        play(dai, project, tmp)
        render_effects(dai, project, tmp)
        failures(dai, project)
        project_checks(dai, project)
        ship(dai, project, tmp)
        foreign_shaders(dai, project, tmp)
        saves_of_two_games(dai, project, tmp)
        start_scene(dai, tmp)
        model_checks(dai, check, tmp, png_samples, mean_colour)
        people_checks(dai, check, tmp, png_samples)
        textures(dai, tmp)
        asset_library(dai, tmp)
        history_checks(dai, check, tmp)
        kit_checks(dai, check, tmp)
        menu_checks(dai, check, tmp)
        ui_checks(dai, check, tmp)
        light_checks(dai, check, tmp, mean_colour)
        power_checks(dai, check, tmp, png_samples)
        cutscene_checks(dai, check, tmp, png_samples)
        area_lamp_checks(dai, check, tmp, mean_colour)
        fire_checks(dai, check, tmp, mean_colour)
        slime_checks(dai, check, tmp, mean_colour)
        decal_checks(dai, check, tmp, mean_colour)
        screen_checks(dai, check, tmp, png_samples)
        mirror_checks(dai, check, tmp, png_samples)
        scene_kit_checks(dai, check, tmp, mean_colour)
        tool_checks(dai, check, tmp)
        text_checks(dai, check, tmp)
        vehicle_checks(dai, check, tmp)
        rays_checks(dai, check, tmp)
        nav_checks(dai, check, tmp)
        scene_check_checks(dai, check, tmp)
        motion_checks(dai, check, tmp, DAI)
        secondary_checks(dai, tmp, check, png_samples)
        tentacle_checks(dai, tmp, check, png_samples)
        sea_checks(dai, check, tmp)
        diving_checks(dai, check, tmp)
        swim_checks(dai, check, tmp)
        seam_checks(dai, check, tmp, png_samples)
        enemy_checks(dai, check, tmp)
        figure_checks(dai, check, tmp)
        use_checks(dai, check, tmp)
        guest = Dai()
        coop_checks(dai, guest, check, tmp)
        guest.close()
        moving_checks(dai, check, tmp)
        first_person_checks(dai, check, tmp)
        scene_change_checks(dai, check, tmp)
        parts_checks(dai, check, tmp)
        destruction_checks(dai, check)
        effect_checks(dai, check, tmp, mean_colour)
        warm_checks(dai, check, tmp)
        occlusion_checks(dai, check, tmp)
        depth_checks(dai, check, os.path.join(tmp, "depth"), png_samples)
        scene_memory_checks(dai, check, os.path.join(tmp, "scene_memory"), png_samples)
        loading_checks(dai, check, os.path.join(tmp, "loading"), RUNTIME)
        gamepad_checks(dai, check, tmp)
        bot_checks(dai, check, tmp, DAI)
        story_checks(dai, check, tmp, png_samples)
        film_checks(dai, check, tmp, png_samples)
        noslide_checks(dai, check, os.path.join(tmp, "noslide"))
        land_checks(dai, check, tmp, png_samples)
        sound_checks(dai, check, tmp)
        sound_event_checks(dai, check, tmp)
        voice_checks(dai, check, tmp)
        cad_checks(dai, check, os.path.join(tmp, "cad"))
        gap_checks(dai, check, os.path.join(tmp, "gaps"))
        command_line_and_mcp(project, tmp)
        dai.close()
    print("%d passed, %d failed" % (passed, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

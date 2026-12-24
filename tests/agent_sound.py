"""Sound and music through build/dai, part of tests/test_agent.py; alone: python3 tests/agent_sound.py

Uses synth presets only, so it needs no downloaded instrument library."""
import json
import os

BAR_TICKS = 120          # 120 bpm, 4/4, 60 ticks per second
THEME = """tempo 120
key Am
seed 2
master lufs=-16
loop
inst pad  = synth:warm_pad
inst beat = synth:kick
inst lead = synth:organ
section a 2 chords="Am F"
 pad:  hold voices=3
 beat: hits "X..." step=1/4
 lead: a4:4 | c5:4
"""
GAME_JS = """var ticks = 0;
function frame() {
    ticks++;
    if (ticks === 1) audio.music("theme", 0.0);
    if (ticks === 150) audio.intensity(0.5);
    if (ticks === 270) { audio.intensity(1.0); audio.stinger("hit"); }
}
"""
LAYERS = [{"tracks": ["pad"], "from": 0}, {"tracks": ["beat"], "from": 0.4},
          {"tracks": ["lead"], "from": 0.8}]


def read(path):
    with open(path, "rb") as f:
        return f.read()


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


def build_project(dai, project):
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Hero", size=[1, 1, 1], position=[0, 0.5, 0])
    dai.ok("scene.add", project=project, name="Camera", kind="camera", position=[0, 6, 8],
           look_at=[0, 0, 0])
    dai.ok("script.write", project=project, path="game.js", source=GAME_JS, attach="Hero")


def effects(dai, check, project, scratch):
    built = dai.ok("sound.build", project=project, name="hit", template="impact", seed=3)
    bank = os.path.join(project, "assets", "audio", "bank.json")
    with open(bank) as f:
        check('"hit"' in f.read(), "the effect is an event of the project bank")
    takes = [dai.ok("sound.build", name="hit", template="impact", seed=3,
                    dir=os.path.join(scratch, d))["files"][0]["file"] for d in ("a", "b")]
    check(read(takes[0]) == read(takes[1]), "same seed, same bytes")
    report = dai.ok("sound.check", file=takes[0], profile="none")
    check(-30 < report["lufs"] < -5 and report["click_times"] == [], "impact measures clean: %s" % report)
    dai.error("E_BAD_PARAM", "sound.build", project=project, name="x", template="kazoo")
    return built["files"][0]["file"]


def music(dai, check, project, scratch, stinger):
    write(os.path.join(project, "music", "theme.score"), THEME)
    again = os.path.join(scratch, "theme.wav")
    args = dict(project=project, score="music/theme.score", name="theme", layers=LAYERS,
                stingers=[{"name": "hit", "file": os.path.basename(stinger), "quantize": "beat"}])
    built = dai.ok("music.build", **args)
    dai.ok("music.build", project=project, score="music/theme.score", out=again)
    check(abs(built["lufs"] - -16) < 1.0, "loudness target met: %s" % built["lufs"])
    check(read(os.path.join(project, "assets/audio/music/theme.wav")) == read(again),
          "rendering twice is bit identical")


def play(dai, check, project, scratch):
    capture = os.path.join(scratch, "run.wav")
    dai.ok("sim.start", project=project)
    dai.ok("sound.record", project=project)
    dai.ok("sim.step", project=project, ticks=480)
    dai.ok("sound.record", project=project, out=capture)
    log = dai.ok("state.events", project=project, kind="music")["events"]
    dai.ok("sim.stop")
    report = dai.ok("sound.check", file=capture, profile="none")
    check(abs(report["seconds"] - 8.0) < 0.1 and report["silent_gaps"] == [],
          "the run is recorded without gaps: %s" % report)
    return log


def check_switches(check, log):
    check(log and log[0]["b"] == "start", "the script starts the music: %s" % log[:1])
    check(any(e["b"] == "stinger" for e in log), "the stinger is logged: %s" % log)
    switches = [(e["tick"], e["b"]) for e in log if e["b"].startswith("bar")]
    check([b.split("layers ")[1] for _, b in switches] == ["0+1", "0+1+2"],
          "one layer more per intensity step: %s" % switches)
    check(all(abs((t + 1) % BAR_TICKS - 1) <= 2 for t, _ in switches), "changes on bar lines: %s" % switches)


def sound_checks(dai, check, tmp):
    scratch = os.path.join(tmp, "sound")
    project = os.path.join(scratch, "game")
    os.makedirs(scratch, exist_ok=True)
    build_project(dai, project)
    music(dai, check, project, scratch, effects(dai, check, project, scratch))
    first = play(dai, check, project, scratch)
    check_switches(check, first)
    check(play(dai, check, project, scratch) == first, "the same run switches at the same ticks")


if __name__ == "__main__":
    import sys
    import tempfile
    import test_agent
    with tempfile.TemporaryDirectory(prefix="dai-sound-") as folder:
        tool = test_agent.Dai()
        sound_checks(tool, test_agent.check, folder)
        tool.close()
    print("sound: %d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

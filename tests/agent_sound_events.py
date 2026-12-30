"""The proof scene of the audio events: variants, cooldown, walls, reverb zones and the film
mix, driven through build/dai and measured on what the mixer really put out."""
import array
import math
import os
import wave

RATE = 48000
TICKS_PER_SECOND = 60
BEEP_EVERY = 12                                     # ticks

SCRIPT = """
var tick = 0, held = {}, loop = 0;
function pressed(key) { var now = input.key(key), hit = now && !held[key]; held[key] = now; return hit; }
function frame() {
    if (input.key("v") && tick++ %% %d === 0) audio.play("beep");
    if (input.key("c")) audio.play("bark");
    if (pressed("o")) loop = audio.play3d("hum", 6, 1, 0);
    if (pressed("w")) loop = audio.play3d("hum", -6, 1, 0);
    if (pressed("p")) loop = audio.play3d("hum", 0, 1, -6);
    if (pressed("x")) audio.stop(loop);
    if (pressed("r")) { audio.listener(0, 1, 20, 0, 0, -1); audio.play("tap"); }
    if (pressed("t")) { audio.listener(0, 1, 40, 0, 0, -1); audio.play("tap"); }
    if (pressed("l")) for (var i = 0; i < 12; ++i) audio.play("loud");
    if (pressed("g")) loop = audio.play("climb");
    if (pressed("m")) loop = audio.play("bed");
    if (pressed("u")) game.pause(true);
}
function paused() {
    if (pressed("k")) audio.play("tap");
    if (pressed("u")) game.pause(false);
}
""" % BEEP_EVERY


def tone(path, level, hz, seconds, climbing=False):
    count = int(RATE * seconds)
    samples = array.array("h", (int(32767 * level * (i / count if climbing else 1) * math.sin(2 * math.pi * hz * i / RATE))
                                for i in range(count)))
    with wave.open(path, "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(samples.tobytes())


def samples_of(path):
    """Both channels, interleaved, as -1..1."""
    with wave.open(path, "rb") as f:
        data = array.array("h", f.readframes(f.getnframes()))
    return [v / 32767 for v in data]


def peak(samples):
    return max((abs(v) for v in samples), default=0.0)


def rms(samples):
    return math.sqrt(sum(v * v for v in samples) / max(1, len(samples)))


def seconds(samples, start, end):
    return samples[int(start * RATE) * 2:int(end * RATE) * 2]


def declare(dai, project, entry, **more):
    dai.ok("sound.declare", project=project, entry=entry, **more)


def build_bank(dai, check, project):
    folder = os.path.join(project, "assets", "audio")
    os.makedirs(folder, exist_ok=True)
    for name, level, hz, length in (("a", 0.1, 500, 0.08), ("b", 0.2, 500, 0.08), ("c", 0.3, 500, 0.08),
                                    ("hum", 0.5, 3000, 1.0), ("tap", 0.5, 800, 0.05), ("loud", 0.9, 200, 1.0)):
        tone(os.path.join(folder, name + ".wav"), level, hz, length)
    tone(os.path.join(folder, "climb.wav"), 0.8, 500, 4.0, climbing=True)
    declare(dai, project, {"name": "climb", "bus": "sfx", "sample": "climb.wav"})
    declare(dai, project, {"name": "bed", "bus": "music", "sample": "hum.wav", "loop": True})
    declare(dai, project, {"name": "beep", "bus": "sfx", "samples": ["a.wav", "b.wav", "c.wav"]})
    declare(dai, project, {"name": "bark", "bus": "sfx", "sample": "a.wav", "cooldown": 1.0})
    declare(dai, project, {"name": "hum", "bus": "sfx", "sample": "hum.wav", "loop": True, "spatial": True,
                           "min_distance": 6})
    declare(dai, project, {"name": "tap", "bus": "sfx", "sample": "tap.wav"})
    declare(dai, project, {"name": "loud", "bus": "sfx", "sample": "loud.wav"})
    refused = dai.raw("sound.declare", project=project, entry={"name": "oops", "sample": "a.wav", "volme": 2})
    check(not refused["ok"] and "volme" in refused["error"]["message"],
          "a misspelled bank key is refused by name: %s" % refused.get("error"))


def build_scene(dai, project):
    def add(name, **more):
        dai.ok("scene.add", project=project, name=name, **more)

    add("Camera", kind="camera", position=[0, 1, 0], tag="MainCamera")
    add("Wall", size=[0.4, 12, 12], position=[-3, 1, 0], motion="static")
    add("Pole", size=[0.1, 4, 0.1], position=[0, 1, -3], motion="static")
    add("Hall", kind="empty", position=[0, 2, 20],
        props={"reverb.enabled": 1, "reverb.size": [8, 4, 8], "reverb.decay": 2.0, "reverb.level": 0.8})
    add("Driver", kind="empty", position=[0, 0, 0])
    dai.ok("script.write", project=project, path="driver.js", source=SCRIPT, attach="Driver")


def record(dai, project, path, steps):
    """steps: (held keys, ticks) one after the other into one recording."""
    dai.ok("sound.record", project=project)
    for keys, ticks in steps:
        dai.ok("sim.step", project=project, ticks=ticks, hold=keys)
    dai.ok("sound.record", project=project, out=path)
    return samples_of(path)


def variants_and_cooldown(dai, check, project, out):
    count = 10
    heard = record(dai, project, os.path.join(out, "beeps.wav"), [(["v"], BEEP_EVERY * count)])
    window = BEEP_EVERY / TICKS_PER_SECOND
    levels = [round(peak(seconds(heard, i * window, (i + 1) * window)), 2) for i in range(count)]
    check(min(levels) > 0 and all(a != b for a, b in zip(levels, levels[1:])),
          "no variant twice in a row: %s" % levels)
    dai.ok("sim.step", project=project, ticks=30, hold=["c"])
    refused = dai.ok("sound.voices", project=project)["refused"]
    check(any(r["event"] == "bark" and r["reason"] == "cooldown" for r in refused),
          "the cooldown refuses, and says so: %s" % refused[-2:])


def walls(dai, check, project, out):
    def hum(key):
        heard = record(dai, project, os.path.join(out, key + ".wav"), [([key], 45)])
        voices = dai.ok("sound.voices", project=project)["voices"]
        dai.ok("sim.step", project=project, ticks=2, hold=["x"])
        dai.ok("sim.step", project=project, ticks=20)
        return rms(seconds(heard, 0.3, 0.7)), [v for v in voices if v["event"] == "hum"]

    open_level, open_voice = hum("o")
    walled_level, walled_voice = hum("w")
    pole_level, pole_voice = hum("p")
    check(open_voice and open_voice[0]["occlusion"] < 0.05, "nothing in the way: %s" % open_voice)
    check(pole_voice and pole_voice[0]["occlusion"] < 0.02 and pole_level > open_level * 0.9,
          "sound goes around a pole: %.4f / %.4f %s" % (pole_level, open_level, pole_voice))
    check(walled_voice and walled_voice[0]["occlusion"] > 0.9 and walled_voice[0]["lowpass_hz"] < 1000,
          "the wall is found: %s" % walled_voice)
    check(walled_level < open_level * 0.15, "behind the wall it is far duller: %.4f / %.4f" % (walled_level, open_level))


def reverb(dai, check, project, out):
    def tail(key):
        heard = record(dai, project, os.path.join(out, "tap_%s.wav" % key), [([key], 60)])
        dai.ok("sim.step", project=project, ticks=240)          # let the hall fall silent
        return rms(seconds(heard, 0.2, 0.9))

    outside, inside = tail("t"), tail("r")
    check(inside > 0.001 and inside > outside * 10, "the zone answers: tail %.5f inside, %.5f outside" % (inside, outside))


def loud(dai, check, project, out):
    heard = record(dai, project, os.path.join(out, "loud.wav"), [(["l"], 30)])
    top = peak(heard)
    check(0.9 < top <= 0.98, "twelve loud voices stay below full scale: %.3f" % top)


def pause(dai, check, project, out):
    """How loud `climb` is tells where in the sound we are."""
    def heard(name, *steps):
        return record(dai, project, os.path.join(out, name + ".wav"), steps)

    before = peak(heard("before", (["g"], 60)))
    dai.ok("sim.step", project=project, ticks=2, hold=["u"])
    dai.ok("sim.step", project=project, ticks=10)
    still = peak(heard("still", ([], 60)))
    check(before > 0.05 and still == 0, "a paused game is silent: %.4f, then %.4f" % (before, still))
    check(peak(heard("menu", (["k"], 10))) > 0.2, "a menu is heard during the pause")
    dai.ok("sim.step", project=project, ticks=2, hold=["u"])
    after = peak(heard("after", ([], 6)))
    check(before <= after < before * 1.35, "the sound goes on where it stopped: %.4f -> %.4f" % (before, after))

    dai.ok("sim.step", project=project, ticks=2, hold=["x"])
    playing = rms(heard("bed", (["m"], 30), ([], 30))[RATE:])
    dai.ok("sim.step", project=project, ticks=2, hold=["u"])
    dai.ok("sim.step", project=project, ticks=30)
    below = rms(heard("bed_paused", ([], 30)))
    dai.ok("sim.step", project=project, ticks=2, hold=["u"])
    dai.ok("sim.step", project=project, ticks=30)
    again = rms(heard("bed_after", ([], 30)))
    check(abs(below / playing - 0.5) < 0.05 and abs(again / playing - 1) < 0.05,
          "music goes on, quieter: %.4f, paused %.4f, after %.4f" % (playing, below, again))


def film_mix(dai, check, project, out):
    tone(os.path.join(project, "music.wav"), 0.9, 200, 2.0)
    with open(os.path.join(project, "loud.film"), "w") as f:
        f.write("size 160x90\nfps 10\nscene scenes/main.daidalos\neffects quality=low\n"
                "music music.wav\nsound loud 0.2 0.2 0.2\nshot still 0 1.0\n  cam.eye 0,2,6\n  cam.target 0,1,0\n")
    folder = os.path.join(out, "film")
    os.makedirs(folder, exist_ok=True)
    report = dai.ok("film.render", project=project, film="loud.film", out=folder, samples=1)
    check(0.1 < report["sound_peak"] < 0.9 and abs(report["loudness_lufs"] + 16) < 0.5,
          "music plus sounds come out as loud as every film: %s" % report)


def sound_event_checks(dai, check, tmp):
    project, out = os.path.join(tmp, "SoundEvents"), os.path.join(tmp, "sound-events-out")
    os.makedirs(out, exist_ok=True)
    dai.ok("project.create", path=project)
    build_bank(dai, check, project)
    build_scene(dai, project)
    dai.ok("sim.start", project=project)
    variants_and_cooldown(dai, check, project, out)
    walls(dai, check, project, out)
    reverb(dai, check, project, out)
    loud(dai, check, project, out)
    check(dai.ok("state.errors")["errors"] == [], "no script errors: %s" % dai.ok("state.errors"))
    dai.ok("sim.stop")
    dai.ok("sim.start", project=project, menu=True)
    pause(dai, check, project, out)
    check(dai.ok("state.errors")["errors"] == [], "no script errors in the pause")
    dai.ok("sim.stop")
    film_mix(dai, check, project, out)


if __name__ == "__main__":
    import sys
    import tempfile
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    sys.argv = [sys.argv[0], os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "dai")]
    import test_agent

    with tempfile.TemporaryDirectory() as folder:
        session = test_agent.Dai()
        sound_event_checks(session, test_agent.check, folder)
        session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

"""Somebody speaks in a film: `say ... by=<node>` moves the mouth, `voice=` is heard and
the music steps back for it. Part of tests/agent_film.py.
"""
import json
import math
import os
import struct
import subprocess
import sys
import wave

RECORDER = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools", "make_voice_lines.py")

RATE = 48000
WHITE = 185             # the sheet is brighter, the sky darker
SHAPES = ["viseme_aa", "viseme_O"]

FILM = """
size 96x96
fps 10
scene scenes/main.daidalos
effects look=plain quality=low
shot talk 0 3
  cam.eye 0,0.25,4
  cam.target 0,0.25,0
  cam.fov 20
"""
ALOUD = FILM + "  say 0.5 2.5 by=Mouth caption=off Aha, aha, aha\n"
VOICED = FILM.replace("scene ", "music voices/hum.wav\nscene ", 1) + "  say 1 2 voice=voices/word.wav Aha\n"


def write_talker(path):
    """A white sheet whose upper edge the open vowels lift: a mouth to look at."""
    place = [(-0.5, -0.5, 0), (0.5, -0.5, 0), (0.5, 0, 0), (-0.5, 0, 0)]
    lift = [(0, 0, 0), (0, 0, 0), (0, 0.6, 0), (0, 0.6, 0)]
    blobs = [b"".join(struct.pack("<3f", *v) for v in rows) for rows in (place, [(0, 0, 1)] * 4, lift)]
    blobs.append(struct.pack("<6H", 0, 1, 2, 0, 2, 3))
    views, at = [], 0
    for blob in blobs:
        views.append({"buffer": 0, "byteOffset": at, "byteLength": len(blob)})
        at += len(blob)
    accessors = [{"bufferView": i, "componentType": 5126, "count": 4, "type": "VEC3", "min": [-1, -1, -1], "max": [1, 1, 1]}
                 for i in range(3)] + [{"bufferView": 3, "componentType": 5123, "count": 6, "type": "SCALAR"}]
    primitive = {"attributes": {"POSITION": 0, "NORMAL": 1}, "indices": 3, "material": 0,
                 "targets": [{"POSITION": 2} for _ in SHAPES]}
    gltf = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": "face", "mesh": 0}],
            "materials": [{"name": "white", "emissiveFactor": [1, 1, 1]}],
            "meshes": [{"name": "face", "primitives": [primitive], "extras": {"targetNames": SHAPES}}],
            "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": at}]}
    text = json.dumps(gltf).encode()
    text += b" " * (-len(text) % 4)
    data = b"".join(blobs)
    data += b"\0" * (-len(data) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(data)))
        f.write(struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(data), b"BIN\0") + data)


def write_wave(path, seconds, level, hertz):
    with wave.open(path, "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(b"".join(struct.pack("<h", int(level * math.sin(2 * math.pi * hertz * i / RATE)))
                               for i in range(int(seconds * RATE))))


def loudest(path, start, end):
    with wave.open(path, "rb") as f:
        f.setpos(int(start * f.getframerate()))
        data = f.readframes(int((end - start) * f.getframerate()))
    return max(abs(v[0]) for v in struct.iter_unpack("<h", data)) / 32768


def build(dai, project):
    dai.ok("project.create", path=project)
    os.makedirs(os.path.join(project, "voices"), exist_ok=True)
    write_talker(os.path.join(project, "assets", "talker.glb"))
    write_wave(os.path.join(project, "voices", "hum.wav"), 4, 6000, 110)
    write_wave(os.path.join(project, "voices", "word.wav"), 0.5, 1500, 300)
    dai.ok("scene.add", project=project, name="Mouth", position=[0, 0, 0], motion="static", props={"node.asset": "talker.glb"})
    dai.ok("scene.add", project=project, name="Box", position=[0, 9, 0], size=[1, 1, 1], motion="static")


def film(project, name, text):
    with open(os.path.join(project, name), "w") as f:
        f.write(text)
    return {"project": project, "film": name}


def mouth_checks(dai, check, project, out, png_samples):
    lines = dai.ok("film.info", **film(project, "aloud.film", ALOUD))["speeches"]
    check(len(lines) == 1 and lines[0]["by"] == "Mouth" and 0.5 < lines[0]["seconds"] <= 2.01, "how long a line is said: %s" % lines)
    folder = os.path.join(out, "aloud")
    dai.ok("film.render", project=project, film="aloud.film", out=folder, samples=1)

    def open_at(picture):
        rows = png_samples(os.path.join(folder, "f%05d.png" % picture))[2]
        return sum(1 for value in b"".join(rows) if value > WHITE)

    seen = [open_at(i) for i in range(30)]
    check(max(seen[5:25]) > seen[0] * 1.5, "the words open the mouth: %s" % seen)
    check(seen[2] == seen[0] and seen[28] == seen[0], "before and after them it is shut: %s" % seen)


def level_checks(dai, check, project, out):
    folder = os.path.join(out, "level")
    for line, wanted in (("", -16), ("loudness -23\n", -23)):
        made = dai.ok("film.render", **film(project, "level.film", line + VOICED), out=folder, samples=1)
        heard = dai.ok("sound.check", file=os.path.join(folder, "audio.wav"))["lufs"]
        check(abs(made["loudness_lufs"] - wanted) < 0.5 and abs(heard - wanted) < 0.5,
              "the mix is brought to %d LUFS: it says %s, measured %s" % (wanted, made["loudness_lufs"], heard))

    def drowned(text):
        found = dai.ok("film.check", **film(project, "level.film", text))["findings"]
        return [f["message"] for f in found if "plays beside it" in f["message"]]

    check(len(drowned(VOICED)) == 1, "a word the music almost covers is told: %s" % drowned(VOICED))
    clear = drowned(VOICED.replace("word.wav", "word.wav volume=4"))
    check(clear == [], "a clear one is not: %s" % clear)


def voice_checks(dai, check, project, out):
    folder = os.path.join(out, "voiced")
    dai.ok("film.render", **film(project, "voiced.film", VOICED), out=folder, samples=1)
    sound = os.path.join(folder, "audio.wav")
    # the word ends at 1.5 s, the music waits a little longer
    before, during = loudest(sound, 0.2, 0.6), loudest(sound, 1.6, 1.9)
    check(0.3 < during / before < 0.5, "the music steps back for a voice: %.3f, then %.3f" % (before, during))
    after = loudest(sound, 2.8, 2.95)
    check(after > 0.95 * before, "and comes back: %.3f" % after)
    found = dai.ok("film.check", **film(project, "cut.film", VOICED.replace("say 1 2", "say 2.8 2.9")))["findings"]
    check(any(f["kind"] == "voice" for f in found), "a voice the film cuts off is told: %s" % found)


def mistake_checks(dai, check, project):
    for wrong, part in (("by=Nobody Aha", "no such node"), ("by=Box Aha", "no mouth"), ("voice=voices/none.wav Aha", "no file")):
        answer = dai.raw("film.render", **film(project, "wrong.film", FILM + "  say 0 1 " + wrong + "\n"),
                         out=os.path.join(project, "wrong"), samples=1)
        check(not answer["ok"] and part in answer["error"]["message"] and "line 10" in answer["error"]["message"],
              "%s is an error: %s" % (wrong, answer))


def recorder_checks(check, project):
    """What is still to be recorded for a film, without recording it."""
    import test_agent           # it imports this file
    lines = FILM + "  say 0 1 voice=voices/new.wav One\\ntwo\n  say 1 2 voice=voices/word.wav Aha\n"
    cast = film(project, "cast.json", json.dumps({"narrator": {"voice": "calm", "reference": "Hello."}}))["film"]
    film(project, "new.film", lines)
    told = subprocess.run([sys.executable, "-B", RECORDER, os.path.join(project, cast), "--film", project, "new.film", "--list"],
                          env=dict(os.environ, DAI=test_agent.DAI), capture_output=True, text=True)
    check(told.stdout.split() == [os.path.join(project, "voices/new.wav"), "en", "One", "two"],
          "only the missing recording is made: %s %s" % (told.stdout, told.stderr))


def speech_checks(dai, check, tmp, png_samples):
    project, out = os.path.join(tmp, "Speech"), os.path.join(tmp, "speech-out")
    os.makedirs(out, exist_ok=True)
    build(dai, project)
    mouth_checks(dai, check, project, out, png_samples)
    voice_checks(dai, check, project, out)
    level_checks(dai, check, project, out)
    mistake_checks(dai, check, project)
    recorder_checks(check, project)

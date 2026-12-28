"""The built in synthesizer through build/dai: voice.speak / voice.sing to files, and
voice.say / voice.sing in a running game, on the same mixer path as every other sound."""
import os
import wave

from agent_sound_events import declare, peak, record

SENTENCE = "Der Park ist heute geschlossen."


def write_project(dai, project):
    dai.ok("project.create", path=project)
    strings = os.path.join(project, "assets", "Strings")
    os.makedirs(strings, exist_ok=True)
    with open(os.path.join(strings, "de.daistr"), "w", encoding="utf-8") as f:
        f.write("daidalos-strings 1\nlang de\nname de\n\nintro.closed %s\n" % SENTENCE)
    os.makedirs(os.path.join(project, "assets", "audio"), exist_ok=True)
    declare(dai, project, {"name": "sfx", "parent": "master"}, list="buses")
    dai.ok("scene.add", project=project, name="Camera", kind="camera", position=[0, 1, 0], tag="MainCamera")


def files(dai, check, project):
    def speak(out, **more):
        reply = dai.ok("voice.speak", project=project, out=out, text=SENTENCE, lang="de", **more)
        with open(reply["file"], "rb") as f:
            return reply, f.read()

    first, a = speak("say/a.wav", lips=True)
    _, b = speak("say/b.wav")
    check(a == b and first["seconds"] > 1.0, "the same request gives the same file: %.2f s" % first["seconds"])
    words = [w["text"] for w in first["words"]]
    check(len(words) == 5 and first["words"][0]["end"] <= first["words"][1]["start"] + 0.001,
          "word times in order: %s" % words)
    check(first["sounds"] and max(first["mouth"]["values"]) > 0.3 and min(first["mouth"]["values"]) < 0.1,
          "sounds and a mouth that opens and shuts")
    song = dai.ok("voice.sing", project=project, out="say/song.wav", voice="1961", tempo=120,
                  notes=[["D5", 2, "Dai"], ["B4", 2, "sy"]])
    with wave.open(song["file"], "rb") as f:
        check(1.9 < f.getnframes() / f.getframerate() < 3.0, "two notes of one second each: %s" % song["seconds"])
    refused = dai.raw("voice.speak", project=project, out="say/no.wav", text="x", voice="nobody")
    check(not refused["ok"] and "nobody" in str(refused.get("error")), "an unknown voice is refused: %s" % refused)


def in_game(dai, check, project, out):
    def run(code):
        return dai.ok("script.eval", code=code)["value"]

    dai.ok("sim.start", project=project)
    handle = run("globalThis.line = voice.say('@intro.closed', {voice: 'robot'})")
    info = run("voice.info(globalThis.line)")
    check(handle > 0 and len(info["words"]) == 5 and info["seconds"] > 1.0 and info["mouth"],
          "voice.say speaks the text of its key in the game's language: %s" % (info and info["seconds"]))
    dai.ok("sim.step", project=project, ticks=2)           # the mixer reports what it has rendered
    voices = dai.ok("sound.voices", project=project)["voices"]
    check(any(v["event"].startswith("voice#") and v["bus"] == "sfx" for v in voices),
          "it is an ordinary voice on a bus: %s" % voices)
    check(peak(record(dai, project, os.path.join(out, "line.wav"), [([], 45)])) > 0.05, "and it is heard")
    run("audio.stop(globalThis.line)")
    dai.ok("sim.step", project=project, ticks=10)
    check(run("audio.playing(globalThis.line)") is False, "audio.stop ends it")
    check(run("voice.sing([['A4', 1, 'la']], {voice: '1961', tempo: 90}) > 0") is True, "a script can sing")
    wrong = dai.raw("script.eval", code="voice.say('x', {pich: 2})")
    check(not wrong["ok"] and "pich" in str(wrong), "a misspelled option is a script error: %s" % wrong)
    dai.ok("sim.stop")


def voice_checks(dai, check, tmp):
    project, out = os.path.join(tmp, "Voice"), os.path.join(tmp, "voice-out")
    os.makedirs(out, exist_ok=True)
    write_project(dai, project)
    files(dai, check, project)
    in_game(dai, check, project, out)


if __name__ == "__main__":
    import sys
    import tempfile
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    sys.argv = [sys.argv[0], os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "dai")]
    import test_agent

    with tempfile.TemporaryDirectory() as folder:
        session = test_agent.Dai()
        voice_checks(session, test_agent.check, folder)
        session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

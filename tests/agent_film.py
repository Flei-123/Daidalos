"""A film made through build/dai alone: rendered twice, in parts, checked.

Also writes its pictures and video when run on its own:

    python3 tests/agent_film.py <output dir>
"""
import filecmp
import os
import shutil
import struct
import wave

from agent_film_direction import direction_checks
from agent_film_figures import figure_checks
from agent_film_motion import motion_checks
from agent_film_speech import speech_checks
from agent_film_titles import title_checks
from agent_film_video import video_checks as recording_checks

SCENE = "scenes/main.daidalos"

FILM = """
size 192x108
fps 10
tempo 120
scene scenes/main.daidalos
effects quality=medium

shot fall 0 1
  cam.eye 0,2,7
  cam.target 0,1,0
  cam.fov 45

shot turn 1 2 dissolve=0.4 subject=Box
  cam.orbit @Box
  cam.angle 0 40
  cam.radius 6
  cam.height 2
  Box.transform.scale 1,1,1 1.6,1.6,1.6
  Lamp.light.intensity 2 12
  fx.vignette 0.4
  say 0.2 0.8 Hello
"""

# 120 bpm: a beat every half second. The second shot is exposed to nothing and,
# in OFF_BEAT, starts between two beats.
DARK = """
size 192x108
fps 10
tempo 120
scene scenes/main.daidalos
shot bright 0 0.5
  cam.eye 0,2,7
  cam.target 0,1,0
shot black 0.5 1
  cam.eye 0,2,7
  env.exposure 0
"""

# Three still pictures of the same moment, without the grain that differs from one to
# the next: aiming straight ahead changes nothing, aiming elsewhere turns the floor.
AIM = """
size 192x108
fps 10
scene scenes/main.daidalos
effects grain=0
shot plain 0 0.1
  cam.eye 0,6,9
  cam.target 0,0,0
shot ahead 0.1 0.2
  cam.eye 0,6,9
  cam.target 0,0,0
  Floor.aim 0,-0.5,-10
shot turned 0.2 0.3
  cam.eye 0,6,9
  cam.target 0,0,0
  Floor.aim 10,3,-10
"""

# The same turned floor twice; the second time a word changes in the same picture,
# which rebuilds the node from the document and must not undo the turn.
TURNED = """
size 192x108
fps 10
scene scenes/main.daidalos
effects grain=0
shot plain 0 0.1
  cam.eye 0,6,9
  cam.target 0,0,0
  Floor.transform.rotation 0,30,0
shot retagged 0.1 0.2
  cam.eye 0,6,9
  cam.target 0,0,0
  Floor.transform.rotation 0,30,0
  Floor.node.tag ground
"""

MUSIC = """
size 64x36
fps 10
scene scenes/main.daidalos
music music/tone.wav
shot listen 0 0.5
  cam.eye 0,2,7
  cam.target 0,1,0
"""

LATE_SOUND = MUSIC.replace("music music/tone.wav\n", "bank music/bank.json\nsound beep 0.1\nsound beep 0.7\n")

OFF_BEAT = DARK.replace("bright 0 0.5", "bright 0 0.6").replace("black 0.5 1", "black 0.6 1")


def build(dai, project):
    dai.ok("project.create", path=project)
    dai.ok("scene.add", project=project, name="Floor", size=[20, 1, 20], position=[0, -0.5, 0], motion="static",
           color=[0.4, 0.5, 0.45])
    dai.ok("scene.add", project=project, name="Box", size=[1, 1, 1], position=[0, 3, 0], motion="dynamic",
           color=[0.9, 0.3, 0.2])
    dai.ok("scene.add", project=project, name="Lamp", kind="empty", position=[2, 3, 2],
           props={"light.mode": 1, "light.intensity": 4, "renderer.enabled": 0})
    # film tracks on env.* need a scene that describes its surroundings
    dai.ok("scene.add", project=project, name="Sky", kind="empty", position=[0, 8, 0],
           props={"environment": "sky=0.5,0.6,0.8 ground=0.2,0.2,0.2 ambient=0.8 exposure=1", "renderer.enabled": 0})
    dai.ok("scene.add", project=project, name="Camera", kind="empty", position=[0, 2, 7],
           props={"camera.mode": 1, "node.tag": "MainCamera", "renderer.enabled": 0})


def write(project, name, text):
    with open(os.path.join(project, name), "w") as f:
        f.write(text)


def pictures(folder):
    return sorted(n for n in os.listdir(folder) if n.endswith(".png"))


def same(folder_a, folder_b, names_a, names_b):
    return all(filecmp.cmp(os.path.join(folder_a, a), os.path.join(folder_b, b), shallow=False)
               for a, b in zip(names_a, names_b))


def render_checks(dai, check, project, out):
    info = dai.ok("film.info", project=project, film="test.film")
    check(info.get("pictures") == 20 and [s["name"] for s in info.get("shots", [])] == ["fall", "turn"],
          "film.info lists the shots: %s" % info)
    whole, again, part = (os.path.join(out, n) for n in ("whole", "again", "part"))
    made = dai.ok("film.render", project=project, film="test.film", out=whole, samples=2)
    check(made.get("pictures") == 20 and len(pictures(whole)) == 20, "20 pictures: %s" % made)
    dai.ok("film.render", project=project, film="test.film", out=again, samples=2)
    check(same(whole, again, pictures(whole), pictures(again)), "a second export is the same")
    # the box is falling: jumping to the second shot has to simulate like playing
    dai.ok("film.render", project=project, film="test.film", out=part, samples=2, shot="turn")
    check(len(pictures(part)) == 10 and same(whole, part, pictures(whole)[10:], pictures(part)),
          "one shot alone equals its pictures in the whole film")
    dai.ok("film.render", project=project, film="test.film", out=part + "b", samples=2, **{"from": 0.5, "to": 0.8})
    check(same(whole, part + "b", pictures(whole)[5:8], pictures(part + "b")), "a time span equals the whole film")
    check(not filecmp.cmp(os.path.join(whole, "f00000.png"), os.path.join(whole, "f00009.png"), shallow=False),
          "the falling box moves")


def video_checks(dai, check, project, out):
    if not shutil.which("ffmpeg"):
        return
    video = os.path.join(out, "film.mp4")
    dai.ok("film.render", project=project, film="test.film", out=video, samples=1)
    check(os.path.getsize(video) > 2000, "an mp4 was written")
    probe = os.popen("ffprobe -v error -select_streams v -show_entries "
                     "stream=codec_name,pix_fmt,color_space,color_primaries,color_transfer -of compact %s" % video).read()
    wanted = ("h264", "yuv420p", "color_space=bt709", "color_primaries=bt709", "color_transfer=bt709")
    check(all(part in probe for part in wanted), "h264 yuv420p, tagged BT.709: %s" % probe)


def sheet_and_check(dai, check, project, out, png_samples):
    sheet = os.path.join(out, "sheet.png")
    dai.ok("film.sheet", project=project, film="test.film", out=sheet, tile=96)
    check(png_samples(sheet)[:2] == (288, 108), "three pictures per shot, two shots")
    write(project, "dark.film", DARK)
    found = dai.ok("film.check", project=project, film="dark.film").get("findings", [])
    check(any(f["kind"] == "black" and f["shot"] == "black" for f in found)
          and not any(f["kind"] == "beat" for f in found), "the black shot is found, the cut is fine: %s" % found)
    write(project, "off.film", OFF_BEAT)
    found = dai.ok("film.check", project=project, film="off.film").get("findings", [])
    check(any(f["kind"] == "beat" and f["shot"] == "black" for f in found), "a cut off the beat: %s" % found)


def error_checks(dai, check, project):
    write(project, "typo.film", FILM.replace("Box.transform.scale", "Bax.transform.scale"))
    answer = dai.raw("film.render", project=project, film="typo.film", out=project + "/never")
    message = (answer.get("error") or {}).get("message", "")
    check("line" in message and "Bax" in message, "a wrong name is told with its line: %s" % answer)
    check(not os.path.exists(project + "/never"), "and nothing was rendered")


def aim_checks(dai, check, project, out):
    write(project, "aim.film", AIM)
    folder = os.path.join(out, "aim")
    dai.ok("film.render", project=project, film="aim.film", out=folder, samples=1)
    plain, ahead, turned = (os.path.join(folder, n) for n in pictures(folder))
    check(filecmp.cmp(plain, ahead, shallow=False), "aiming straight ahead leaves a node as it was")
    check(not filecmp.cmp(plain, turned, shallow=False), "aim turns a node towards its point")


def rebuild_checks(dai, check, project, out):
    write(project, "turned.film", TURNED)
    folder = os.path.join(out, "turned")
    dai.ok("film.render", project=project, film="turned.film", out=folder, samples=1)
    plain, retagged = (os.path.join(folder, n) for n in pictures(folder))
    check(filecmp.cmp(plain, retagged, shallow=False), "a changed word keeps the pose of the same picture")


def write_tone(path, level):
    """One second of a constant sample, enough to tell sound from silence."""
    with wave.open(path, "wb") as tone:
        tone.setnchannels(1)
        tone.setsampwidth(2)
        tone.setframerate(48000)
        tone.writeframes(struct.pack("<h", level) * 48000)


def music_checks(dai, check, project, out):
    os.makedirs(os.path.join(project, "music"), exist_ok=True)
    write_tone(os.path.join(project, "music", "tone.wav"), 12000)
    write_tone(os.path.join(project, "music", "silence.wav"), 0)
    write(project, "music.film", MUSIC)
    made = dai.ok("film.render", project=project, film="music.film", out=os.path.join(out, "music"), samples=1)
    check(made.get("sound_peak", 0) > 0.1, "music from its first sample is heard: %s" % made)
    write(project, "silent.film", MUSIC.replace("tone.wav", "silence.wav"))
    found = dai.ok("film.check", project=project, film="silent.film").get("findings", [])
    check(any(f["kind"] == "sound" and "silent" in f["message"] for f in found), "a silent track is told: %s" % found)
    write(project, "music/bank.json", '{"events":[{"name":"beep","sample":"tone.wav"}]}')
    write(project, "late.film", LATE_SOUND)
    found = dai.ok("film.check", project=project, film="late.film").get("findings", [])
    late = [f["message"] for f in found if "after the film ends" in f["message"]]
    check(len(late) == 1 and "0.70" in late[0], "a sound past the end is told, one inside is not: %s" % found)


def camera_checks(dai, check, project, out, png_samples):
    near, far = os.path.join(out, "wide.png"), os.path.join(out, "narrow.png")
    dai.ok("scene.set", project=project, node="Camera", props={"camera.fov": 70})
    dai.ok("render.shot", project=project, out=near, width=96, height=54)
    dai.ok("scene.set", project=project, node="Camera", props={"camera.fov": 20})
    dai.ok("render.shot", project=project, out=far, width=96, height=54)
    check(png_samples(near)[2] != png_samples(far)[2], "camera.fov of the scene reaches the game")
    plain, dark = os.path.join(out, "plain.png"), os.path.join(out, "vignette.png")
    dai.ok("render.shot", project=project, out=plain, width=96, height=54, effects="quality=low")
    dai.ok("render.shot", project=project, out=dark, width=96, height=54, effects="quality=low vignette=0.9")
    corner = lambda path: sum(png_samples(path)[2][0][:3])
    check(corner(dark) < corner(plain), "vignette= darkens the corners")


LAMP_FILM = """
size 64x36
fps 10
effects quality=low
scene scenes/main.daidalos
shot night 0 0.5
  cam.eye 0,3,4
  cam.target 0,0,0
  env.exposure 1
  CheckLamp.light.enabled ease=hold 0:0 0.2:1
"""


def lamp_checks(dai, check, project, out, png_samples):
    """A lamp a film switches on shines in that picture, not at the next look for lamps."""
    dai.ok("scene.add", project=project, name="CheckGround", size=[20, 0.2, 20], position=[0, -0.1, 0])
    dai.ok("scene.add", project=project, name="CheckLamp", kind="light", position=[0, 1, 0], intensity=60, range=12,
           props={"light.enabled": 0})
    write(project, "lamp.film", LAMP_FILM)
    made = os.path.join(out, "lamp")
    dai.ok("film.render", project=project, film="lamp.film", out=made, samples=1)
    bright = lambda number: sum(sum(p[:3]) for p in png_samples(os.path.join(made, "f%05d.png" % number))[2])
    check(bright(3) > bright(1) * 1.1, "the lamp switched on at 0.2 s shines at 0.3 s: %d -> %d" % (bright(1), bright(3)))


LOOK = """
size 192x108
fps 10
scene scenes/main.daidalos
{looks}
shot near 0 0.1 subject=Box
  cam.eye 0,1,4
  cam.target 0,1,0
  cam.lens 85
{lines}
"""


def look_checks(dai, check, project, out):
    """A film that says nothing wears a look and focuses on its subject; naming them gives the same or switches them off."""
    def picture(name, looks="", lines=""):
        write(project, "look.film", LOOK.format(looks=looks, lines=lines))
        dai.ok("film.render", project=project, film="look.film", out=os.path.join(out, name), samples=1)
        with open(os.path.join(out, name, "f00000.png"), "rb") as f:
            return f.read()
    silent, sharp = picture("look_silent"), picture("look_sharp", lines="  cam.focus 0")
    plain = picture("look_plain", "effects look=plain")
    check(silent == picture("look_named", "effects look=cinema"), "a film without a look wears cinema")
    check(silent != sharp, "the camera focuses on the subject; cam.focus 0 makes all sharp")
    check(plain not in (silent, sharp), "look=plain shows the scene as it is")
    check(plain == picture("look_back", "effects look=lamplight", "  effects look=plain"), "the look of a shot replaces the film's")


def film_checks(dai, check, tmp, png_samples):
    project, out = os.path.join(tmp, "Film"), os.path.join(tmp, "film-out")
    os.makedirs(out, exist_ok=True)
    build(dai, project)
    write(project, "test.film", FILM)
    render_checks(dai, check, project, out)
    video_checks(dai, check, project, out)
    sheet_and_check(dai, check, project, out, png_samples)
    error_checks(dai, check, project)
    aim_checks(dai, check, project, out)
    rebuild_checks(dai, check, project, out)
    music_checks(dai, check, project, out)
    camera_checks(dai, check, project, out, png_samples)
    look_checks(dai, check, project, out)
    direction_checks(dai, check, project, out)
    lamps = os.path.join(tmp, "Lamps")
    build(dai, lamps)
    lamp_checks(dai, check, lamps, out, png_samples)
    motion_checks(dai, check, tmp, png_samples)
    figure_checks(dai, check, tmp)
    speech_checks(dai, check, tmp, png_samples)
    recording_checks(dai, check, tmp, png_samples)
    title_checks(dai, check, tmp, project, png_samples)


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    film_checks(session, test_agent.check, os.path.abspath(sys.argv[1]), test_agent.png_samples)
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

"""Titles, colour grade, coloured fades and footage, through build/dai alone.

Part of tests/agent_film.py.
"""
import filecmp
import os
import subprocess

from agent_film_video import pictures, write_png

BLUE = (40, 80, 160)

FILM = """
size 192x108
fps 10
scene scenes/main.daidalos
effects quality=low
style default enter=rise,blur enter_time=0.4 pace=0.1 size=0.18 y=0.5

shot world 0 1
  cam.eye 0,2,7
  cam.target 0,1,0
  say 0.2 1 Two words
shot part 1 1.6 fade_in=0.2 from=1,0,0
  footage parts
shot graded 1.6 2
  footage parts/f0.png               # one picture stands as long as the shot
  fx.saturation -1
shot lifted 2 2.4
  footage parts
  fx.gamma 0.6
"""

CROWDED = """
size 192x108
fps 10
scene scenes/main.daidalos
shot a 0 2
  cam.eye 0,2,7
  cam.target 0,1,0
  say 0 2 y=0.5 One title
  say 0 2 y=0.5 Another one
"""


def write(project, name, text):
    with open(os.path.join(project, name), "w") as f:
        f.write(text)


def near(pixel, colour, slack=2):
    return all(abs(a - b) <= slack for a, b in zip(pixel, colour))


def pictures_checks(check, folder, png_samples):
    names = pictures(folder)
    check(len(names) == 24, "24 pictures: %d" % len(names))
    first_pixel = lambda i: png_samples(os.path.join(folder, names[i]))[2][0]
    check(near(first_pixel(10), (255, 0, 0)), "a fade from red starts red: %s" % list(first_pixel(10)))
    check(near(first_pixel(13), BLUE), "footage keeps its colours: %s" % list(first_pixel(13)))
    grey = first_pixel(17)
    check(max(grey[:3]) - min(grey[:3]) <= 1, "saturation -1 is black and white: %s" % list(grey))
    lifted = first_pixel(21)
    check(all(a > b + 8 for a, b in zip(lifted, BLUE)), "gamma brightens: %s" % list(lifted))
    text = png_samples(os.path.join(folder, names[7]))[2]     # entered, not yet leaving
    check(sum(1 for p in text if min(p[:3]) > 235) > 5, "the title is on the picture")


def title_checks(dai, check, tmp, project, png_samples):
    out = os.path.join(tmp, "film-titles")
    os.makedirs(out, exist_ok=True)
    os.makedirs(os.path.join(project, "parts"), exist_ok=True)
    write_png(os.path.join(project, "parts", "f0.png"), 192, 108, BLUE)
    write(project, "titles.film", FILM)
    whole, part = os.path.join(out, "whole"), os.path.join(out, "part")
    dai.ok("film.render", project=project, film="titles.film", out=whole, samples=2)
    pictures_checks(check, whole, png_samples)
    # a still picture is read by the engine itself: footage of one needs no ffmpeg
    bare = os.path.join(out, "no-ffmpeg")
    run = subprocess.run([dai.p.args[0], "film.render", "project=" + project, "film=titles.film", "out=" + bare,
                          "from=1.6", "to=2", "samples=1"], capture_output=True, text=True, timeout=600,
                         env=dict(os.environ, DAI_FFMPEG=os.path.join(out, "no-such-ffmpeg")))
    check(run.returncode == 0 and len(pictures(bare)) == 4, "footage of one picture without ffmpeg: " + run.stdout)
    # halfway into the entrance, and across the cut into footage: a jump shows what playing shows
    dai.ok("film.render", project=project, film="titles.film", out=part, samples=2, **{"from": 0.4, "to": 1.3})
    wanted, got = pictures(whole)[4:13], pictures(part)
    check(len(got) == 9 and all(filecmp.cmp(os.path.join(whole, a), os.path.join(part, b), shallow=False)
                                for a, b in zip(wanted, got)), "a time span equals the whole film: %s" % got)
    write(project, "crowded.film", CROWDED)
    found = dai.ok("film.check", project=project, film="crowded.film").get("findings", [])
    check(any(f["kind"] == "title" and "overlap" in f["message"] for f in found), "overlapping titles: %s" % found)

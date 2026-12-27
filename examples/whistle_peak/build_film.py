#!/usr/bin/env python3
"""Builds the park and, beside its four scenes, what the film "Whistle Peak" needs.

    examples/whistle_peak/build_film.py [OUT]         default: examples/whistle_peak/project
    --silent                                          no sound: that needs the Aulos studio
    --render VIDEO.mp4                                also render the film, 1080p at 30 pictures (wants a GPU)

The dai binary is build/dai, or what DAI_BIN names.
"""
import argparse
import os
import shutil
import subprocess

import build
from film import scenes, sounds, timeline
from dai_mcp import DAI
from greybox import HERE

FILM = "whistle_peak.film"
SCORE = "whistle_peak_film.score"


def build_film(out, sounds_too=True):
    build.build(out, sounds_too)
    for number, make in enumerate((scenes.build_park_scene, scenes.build_crash_scene)):
        place = make(out)
        if number == 0 and sounds_too:
            sounds.add_sounds(place)
            music = os.path.join(out, "music")
            os.makedirs(music, exist_ok=True)
            shutil.copy(os.path.join(HERE, "film", SCORE), music)
            place.order("music.build", project=out, score="music/" + SCORE, out="music/whistle_peak_film.wav")
        place.stop()
    with open(os.path.join(out, FILM), "w") as f:
        f.write(timeline.film_text(out, sounds_too))


def render(project, video):
    subprocess.run([DAI, "film.render", "project=" + project, "film=" + FILM, "out=" + os.path.abspath(video)], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out", nargs="?", default=os.path.join(HERE, "project"))
    parser.add_argument("--silent", action="store_true", help="no sounds and no music")
    parser.add_argument("--render", metavar="VIDEO", help="render the finished film to this file")
    arguments = parser.parse_args()
    out = os.path.abspath(arguments.out)
    build_film(out, not arguments.silent)
    if arguments.render:
        render(out, arguments.render)
    print("built", os.path.join(out, FILM))

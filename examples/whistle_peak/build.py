#!/usr/bin/env python3
"""Builds the amusement park Whistle Peak: four scenes, playable to the end, from the road to the theatre and the shore dressed.

    examples/whistle_peak/build.py [OUT]              default: examples/whistle_peak/project
    DAI_BIN=...                                       another build of `dai`
"""
import argparse
import os
import shutil

import place_lake
import place_park
import place_station
import place_theatre
import films
import recordings
from soundscape import ambience, music, steps
from greybox import HERE
from project_builder import RECIPES

PLACES = [place_park, place_theatre, place_lake, place_station]
# What it reflects and shines in, and how strongly it shines.
GLOWING = {"bulb": ([1, 0.36, 0.07], 2.4), "bulb_off": ([0.42, 0.38, 0.31], 0), "headlight": ([1, 0.95, 0.8], 30)}
# colour, roughness, metallic
PLAIN = {"rail": ([0.10, 0.065, 0.05], 0.42, 0.7), "paint_red": ([0.36, 0.035, 0.025], 0.4, 0.2),
         "paint_cream": ([0.72, 0.6, 0.4], 0.45, 0.1)}
# Tiling grounds: name of the material, graph of examples/models/park_kit/textures.
GROUNDS = {"snow": "snow", "snow_broken": "snow_broken", "road": "snowy_road", "paving": "snowy_paving", "timber": "old_boards",
           "trestle": "trestle", "paper": "wallpaper", "plaster": "old_plaster", "carpet": "carpet", "concrete": "concrete"}
SOUNDS = {"gate": {"template": "door", "size": 2}, "generator": {"template": "engine", "rpm": 900, "length": 3}}
# The game's notes, played by real instruments: recording, seconds, playback rate (a list glides).
PICCOLO = "Woodwinds/Piccolo/Sus/piccolo_G6_sustain1.wav"
MUSIC_BOX = "Percussion/Glock/glock_medium_C5.wav"
NOTES = {"whistle_short": (PICCOLO, 0.18, 1.0), "whistle_long": (PICCOLO, 0.7, [[0, 1.0], [0.7, 1.12]]),
         "organ_short": (MUSIC_BOX, 0.5, 1.0), "organ_long": (MUSIC_BOX, 1.2, 1.26),
         "voice": ("Woodwinds/Bassoon/sus/PSBassoon_A3_v1_1.wav", 0.6, [[0, 1.0], [0.6, 0.82]])}
BUDGET = '{ "triangles": 1500000, "draw_calls": 700, "texture_mb": 700, "gpu_ms": 8 }\n'


def write_shared(project):
    """What the scenes have in common: behaviours, words, glowing materials, settings."""
    assets = os.path.join(project, "assets")
    for path in os.listdir(os.path.join(HERE, "scripts")):
        shutil.copy(os.path.join(HERE, "scripts", path), assets)
    shutil.copytree(os.path.join(HERE, "texts"), os.path.join(assets, "Strings"), dirs_exist_ok=True)
    for name, (color, brightness) in GLOWING.items():
        with open(os.path.join(assets, name + ".daimat"), "w") as f:
            f.write("daidalos-material 1\ncolor %g %g %g\nemissive_color %g %g %g\nemissive %g\n" % (*color, *color, brightness))
    for name, (color, roughness, metallic) in PLAIN.items():
        with open(os.path.join(assets, name + ".daimat"), "w") as f:
            f.write("daidalos-material 1\ncolor %g %g %g\nroughness %g\nmetallic %g\n" % (*color, roughness, metallic))
    os.makedirs(os.path.join(project, "settings"), exist_ok=True)
    with open(os.path.join(project, "settings", "project.txt"), "w") as f:
        f.write("daidalos-project-settings 1\napp-name Whistle Peak\nlanguage en\ndefault-scene scenes/park.daidalos\n")


def add_grounds(place):
    textures = os.path.join(RECIPES, "park_kit", "textures")
    place.folder("ground")
    for name, graph in GROUNDS.items():
        place.order("texture.bake", texture=os.path.join(textures, graph + ".daitex"),
                    out=os.path.join(place.folder("ground"), name), material=os.path.join(place.project, "assets", name + ".daimat"))


def add_sounds(place):
    for name, (path, length, rate) in NOTES.items():
        recordings.note(place, name, path, length, rate)
    for name, options in SOUNDS.items():
        place.order("sound.build", project=place.project, name=name, **options)
    for part in (ambience, steps, music):
        part.add_sounds(place)


def build(out, sounds=True):
    for number, place in enumerate(PLACES):
        scene = place.build(out)
        if number == 0:
            write_shared(out)
            add_grounds(scene)
            if sounds:
                add_sounds(scene)
        with open(os.path.join(out, scene.scene.replace(".daidalos", ".budget.json")), "w") as f:
            f.write(BUDGET)
        scene.stop()
    films.write_films(out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out", nargs="?", default=os.path.join(HERE, "project"))
    parser.add_argument("--silent", action="store_true", help="no sounds: they need the Aulos studio")
    arguments = parser.parse_args()
    build(os.path.abspath(arguments.out), not arguments.silent)
    print("built", arguments.out)

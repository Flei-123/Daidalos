#!/usr/bin/env python3
"""Builds everything the film "Nachtschicht" is shot in: the pump room, the platform outside, two people, the sounds.

    examples/night_shift/build.py [models] [room] [sea] [sounds]      nothing named = all of it

Everything it writes lies in examples/night_shift/project/. DAI_BIN=... picks another build of `dai`."""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
EXAMPLES = os.path.dirname(HERE)
sys.path[:0] = [HERE, os.path.join(EXAMPLES, "..", "tools"), os.path.join(EXAMPLES, "pump_room"), os.path.join(EXAMPLES, "storm_sea"),
                os.path.join(EXAMPLES, "whistle_peak")]
import models  # noqa: E402
import room  # noqa: E402
import sea  # noqa: E402
import sounds  # noqa: E402
from dai_mcp import DAI  # noqa: E402
from stage import PROJECT, Stage  # noqa: E402

FILM = "night_shift.film"
FONT = os.path.join(EXAMPLES, "models", "fonts", "InterDisplay-Medium.ttf")


def build_models():
    models.build(PROJECT, DAI)


def build_scene(place):
    stage = Stage(PROJECT, place.SCENE)
    place.build(stage)
    stage.stop()


def build_sounds():
    stage = Stage(PROJECT, "scenes/empty.daidalos")
    sounds.build(stage)
    stage.stop()


STEPS = {"models": build_models, "room": lambda: build_scene(room), "sea": lambda: build_scene(sea), "sounds": build_sounds}


def main(wanted):
    unknown = [step for step in wanted if step not in STEPS]
    if unknown:
        sys.exit("no step '%s', there are: %s" % (unknown[0], ", ".join(STEPS)))
    setup = Stage(PROJECT, "scenes/empty.daidalos")
    setup.library(os.path.join(HERE, "licences.json"))
    setup.stop()
    shutil.copy(FONT, setup.folder("fonts"))
    shutil.copy(os.path.join(HERE, FILM), PROJECT)
    for step in wanted or STEPS:
        STEPS[step]()
    print("built", PROJECT)


if __name__ == "__main__":
    main(sys.argv[1:])

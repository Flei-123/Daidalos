#!/usr/bin/env python3
"""Builds the comparison scenes from nothing and bakes their light.

    ./build.py [interior|street_day|street_night ...]     default: all of them
    DAI_BIN=...                                           another build of `dai`
"""
import sys

import interior
from stage import Engine, Failed, Stage, new_project

SCENES = {"interior": (interior.SCENE, interior.build)}


def main(names):
    engine = Engine()
    new_project(engine)
    for name in names or SCENES:
        path, build = SCENES[name]
        stage = Stage(engine, path)
        build(stage)
        light = stage.run("light.bake")
        print("%s: %d nodes, light of %d pieces in %.1f s" % (name, stage.count, light["pieces"], light["seconds"]))
    engine.stop()


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except Failed as error:
        sys.exit("graphics_target: %s" % error)

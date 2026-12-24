#!/usr/bin/env python3
"""Builds the comparison scenes and bakes their light.

    ./build.py [interior|street_day|street_night ...]     default: all of them
    DAI_BIN=...                                           another build of `dai`
"""
import sys

import interior
import street
from assets import open_project
from stage import Engine, Failed, Stage

SCENES = {
    "interior": (interior.SCENE, interior.build),
    "street_day": (street.DAY, street.build_day),
    "street_night": (street.NIGHT, street.build_night),
}


def main(names):
    engine = Engine()
    open_project(engine)
    for name in names or SCENES:
        path, build = SCENES[name]
        stage = Stage(engine, path)
        build(stage, engine)
        light = stage.run("light.bake")
        print("%s: %d nodes, light of %d pieces in %.1f s" % (name, stage.count, light["pieces"], light["seconds"]))
    engine.stop()


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except Failed as error:
        sys.exit("graphics_target: %s" % error)

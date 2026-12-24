#!/usr/bin/env python3
"""Photographs the comparison scenes from their fixed cameras.

    ./render.py OUT_DIR [--scene interior] [--quality high] [--size 1920x1080]
                [--ticks 60] [--effects "bloom=off"]
"""
import argparse
import os
import sys

import interior
import street
from stage import PROJECT, Engine

SCENES = {
    "interior": (interior.SCENE, interior.CAMERAS),
    "street_day": (street.DAY, street.CAMERAS),
    "street_night": (street.NIGHT, street.CAMERAS),
}
FIELD_OF_VIEW = 62


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out")
    parser.add_argument("--scene", choices=sorted(SCENES), action="append")
    parser.add_argument("--camera", action="append")
    parser.add_argument("--quality", default="high", choices=["low", "medium", "high", "ultra"])
    parser.add_argument("--effects", default="")
    parser.add_argument("--size", default="1920x1080")
    parser.add_argument("--ticks", type=int, default=0, help="steps before the picture")
    options = parser.parse_args()
    width, height = (int(n) for n in options.size.split("x"))
    os.makedirs(options.out, exist_ok=True)
    engine = Engine()
    for name in options.scene or SCENES:
        path, cameras = SCENES[name]
        for camera in options.camera or cameras:
            picture = os.path.abspath(os.path.join(options.out, "%s_%s.png" % (name, camera.lower())))
            eye, target = cameras[camera]
            answer = engine.call("render.shot", {
                "project": PROJECT, "scene": path, "out": picture, "eye": eye, "target": target,
                "fov": FIELD_OF_VIEW, "width": width, "height": height, "ticks": options.ticks,
                "effects": ("quality=%s %s" % (options.quality, options.effects)).strip()})
            if not answer["ok"]:
                sys.exit("%s: %s" % (picture, answer["error"]))
            print(picture)
    engine.stop()


if __name__ == "__main__":
    main()

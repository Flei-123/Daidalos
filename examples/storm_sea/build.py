#!/usr/bin/env python3
"""Builds a piece of an oil rig in a sea at night, one scene for each weather and one in
which the storm rises (docs/SEA.md).

    examples/storm_sea/build.py         DAI_BIN=... for another build of `dai`

Everything it writes lies in examples/storm_sea/project/.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import rig  # noqa: E402
from project_builder import ProjectBuilder  # noqa: E402

PROJECT = os.path.join(HERE, "project")
STRENGTHS = {"calm": 0.0, "breeze": 0.45, "hurricane": 1.0, "rising": 0.0}

NIGHT = ("sky=0.020,0.030,0.050 ground=0.006,0.008,0.012 ambient=0.7 exposure=1.5 fog=0.0006 "
         "fog_color=0.010,0.015,0.024 shadow_extent=90")
HORIZON = "0:0.030,0.038,0.050;0.1:0.021,0.030,0.045;0.4:0.010,0.016,0.028;1:0.005,0.009,0.017"
MOON = [0.45, 0.42, -0.79]
# colour, roughness, metallic; the plain ones wear nothing
PLAIN = {"dark": ((0.05, 0.055, 0.06), 0.6, 0.6), "paint": ((0.62, 0.36, 0.05), 0.5, 0.0),
         "white": ((0.52, 0.52, 0.49), 0.55, 0.0)}
RUSTY = {"yellow": (1.5, 0.95, 0.22), "plate": (0.62, 0.42, 0.36)}       # tints of the painted, rusting steel
SOUNDS = ("wind", "rain", "sea", "splash")
THUNDER = {"thunder_near": {"size": 1.4, "tone": 0.8, "variations": 3}, "thunder": {"size": 1.8, "tone": 0.45, "variations": 3},
           "thunder_far": {"size": 2.6, "tone": 0.1, "variations": 3}}


def write_materials(sea):
    folder = sea.folder("materials")

    def write(name, text):
        with open(os.path.join(folder, name + ".daimat"), "w") as f:
            f.write("daidalos-material 1\n" + text)

    for name, (color, roughness, metallic) in PLAIN.items():
        write(name, "color %g %g %g\nroughness %g\nmetallic %g\n" % (*color, roughness, metallic))
    for name, color in rig.GLASS.items():
        write("lit_" + name, "color %g %g %g\nemissive_color %g %g %g\nemissive 14\n" % (*color, *color))
    sea.order("texture.bake", texture="rust", out=os.path.join(folder, "rust"), material=os.path.join(folder, "rust.daimat"))
    with open(os.path.join(folder, "rust.daimat")) as f:
        lines = [line for line in f if not line.startswith(("daidalos", "color", "triplanar"))]
    for name, tint in RUSTY.items():
        write(name, "color %g %g %g\ntriplanar_scale 2.2\n" % tint + "".join(lines))
    return {name: "materials/%s.daimat" % name for name in (*PLAIN, *RUSTY)}


def add_sounds(sea):
    for name in SOUNDS:
        sea.order("sound.build", project=PROJECT, name=name, recipe_file=os.path.join(HERE, "sounds", name + ".json"), variations=2)
    for name, options in THUNDER.items():
        sea.order("sound.build", project=PROJECT, name=name, template="thunder", **options)


def add_night(sea):
    sea.add("Surroundings", kind="empty", props={"environment": NIGHT})
    sea.add("Moon", kind="light", light="sun", look_at=MOON, intensity=0.16, props={"light.color": [0.62, 0.74, 1.0]})
    sea.add("Sky", kind="sky", props={
        "sky.sunward": HORIZON, "sky.toward": MOON, "sky.clouds": 0.45, "sky.heaps": 0.5,
        "sky.cloudLow": [0.030, 0.036, 0.046], "sky.cloudLowUp": 0.1, "sky.cloudHigh": [0.046, 0.056, 0.074],
        "sky.cloudHighUp": 0.6, "sky.cloudDrift": [0.004, 0, 0.005], "sky.stars": 0.5, "sky.starsUp": 0.15})


def add_sea(sea, strength):
    sea.add("Sea", kind="water", position=[0, 0, 0], size=[16000, 0, 16000], props={
        "water.color": [0.006, 0.022, 0.026], "water.deepColor": [0.002, 0.009, 0.013], "water.waveStrength": 0.5,
        "water.waveSize": 2.2, "water.flow": [0.5, 0, 0.6], "water.seaHeight": 9, "water.seaLength": 170})
    sea.add("Weather", kind="storm", props={"storm.strength": strength})


def build(name, strength):
    sea = ProjectBuilder(PROJECT, "scenes/%s.daidalos" % name)
    steel = write_materials(sea)
    add_night(sea)
    add_sea(sea, strength)
    rig.add_rig(sea, steel)
    sea.add("Sounds", kind="empty")
    behave(sea, "Sounds", "weather_sound.js")
    if name == "rising":
        sea.add("Rising", kind="empty")
        behave(sea, "Rising", "storm_rises.js")
    sea.add("Camera", kind="camera", position=[25, 9, 34], look_at=[-1, 6, 0], tag="MainCamera",
            props={"camera.fov": 52, "camera.near": 0.2, "camera.far": 9000})
    return sea


def behave(sea, node, script):
    with open(os.path.join(HERE, "scripts", script)) as source:
        sea.order("script.write", project=PROJECT, scene=sea.scene, path=script, source=source.read(), attach=node)


if __name__ == "__main__":
    for scene, how_strong in STRENGTHS.items():
        last = build(scene, how_strong)
        if scene == "calm":
            add_sounds(last)
        last.stop()
    print("built", PROJECT)

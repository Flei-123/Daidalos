#!/usr/bin/env python3
"""Builds a proving ground for cars: seven surfaces side by side, a skate park for cars,
rough tracks for the suspension, a skid pad and things to run into.

    examples/proving_ground/build.py          DAI_BIN=... for another build of `dai`

Everything it writes lies in examples/proving_ground/project/. The photographed grounds and the
sky come from the libraries named in licences.json.
"""
import json
import os
import random
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import cars  # noqa: E402
import course  # noqa: E402
import paint  # noqa: E402
from project_builder import ProjectBuilder  # noqa: E402

PROJECT, SCENE = os.path.join(HERE, "project"), "scenes/ground.daidalos"
HALF = 215                              # metres from the middle to the wall
SKY = "kloofendal_43d_clear_puresky"
LANES = ("asphalt", "wet", "gravel", "grass", "sand", "snow", "ice")
LANE_WIDTH, LANE_START, LANE_LENGTH = 9, -50, 150
CIRCLE = (-5, 150)                      # middle of the skid pad, x and z
RINGS = (("ice", 12), ("wet", 24))      # surface, outer radius; the plain ground around them


class Ground(ProjectBuilder):
    def __init__(self):
        super().__init__(PROJECT, SCENE)
        with open(os.path.join(HERE, "texts", "signs.json")) as f:
            self.words = json.load(f)

    def stop_at(self, name, x, z, yaw=0, sign_side=5.5, sign_ahead=14, **sign):
        """Where the car is set down for an obstacle, and the board that names it."""
        self.add("Stop_" + name, kind="empty", position=[x, 0, z], rotation=course.angles(0, yaw, 0))
        if name in self.words:
            place = course.Place(self, "", x, z, yaw)
            paint.sign(self, name, *self.words[name], place.at(sign_ahead, 0, sign_side), yaw, **sign)

    def behave(self, node, script, parts=()):
        """`parts` are what the behaviour includes."""
        for name in (*parts, script):
            with open(os.path.join(HERE, "scripts", name)) as source:
                self.order("script.write", project=self.project, scene=self.scene, path=name, source=source.read(),
                           **({"attach": node} if name == script else {}))


def surroundings(g):
    g.add("World", kind="empty", props={"environment": "sky_picture=library/polyhaven/%s/%s.hdr sky_turn=150 exposure=0.62 "
                                        "shadow_extent=70 fog=0.0012 fog_color=0.42,0.5,0.6" % (SKY, SKY)})
    g.add("Base", position=[0, -0.5, 0], size=[2 * HALF, 1, 2 * HALF], motion="static",
          props={"material": "ground/base.daimat", "rigidbody.surface": "asphalt"})
    g.add("Around", position=[0, -1.2, 0], size=[4000, 2, 4000], motion="static",
          props={"material": "ground/sand.daimat", "rigidbody.surface": "sand"})
    along, across = (2 * HALF, 1), (1, 2 * HALF)
    for i, (x, z, (wide, deep)) in enumerate(((0, -HALF, along), (0, HALF, along), (-HALF, 0, across), (HALF, 0, across))):
        g.add("Wall%d" % i, position=[x, 0.7, z], size=[wide, 1.4, deep], motion="static", props={"material": "ground/wall.daimat"})


def lanes(g):
    """The same run-up and the same line on every surface; the metres to standstill are read off the ground."""
    middle = LANE_START - LANE_LENGTH / 2
    for i, name in enumerate(LANES):
        x = (i - (len(LANES) - 1) / 2) * LANE_WIDTH
        g.add("Lane_" + name, position=[x, -0.115, middle], size=[LANE_WIDTH - 0.4, 0.25, LANE_LENGTH], motion="static",
              props={"material": "ground/%s.daimat" % name, "rigidbody.surface": name})
        g.stop_at(name, x, 45, sign_side=0, sign_ahead=45 - LANE_START + LANE_LENGTH + 3,
                  under=3.2, gate=LANE_WIDTH - 0.1)
        paint.line(g, "Brake_%s" % name, [x, 0.01, LANE_START], [LANE_WIDTH - 0.8, 0.5], material="ground/stop.daimat")
        for metres in range(10, LANE_LENGTH, 10):
            z = LANE_START - metres
            paint.line(g, "Mark_%s%d" % (name, metres), [x, 0.01, z], [LANE_WIDTH - 0.8, 0.14])
            g.add("Metres_%s%d" % (name, metres), kind="decal", position=[x - 3.3, 0.01, z + 0.9], size=[1.7, 1.7, 0.3],
                  rotation=[-90, 0, 0], props={"material": "signs/metres%d.daimat" % metres, "decal.opacity": 0.9})


def skate_park(g):
    """East: jumps, loop, half pipe, steep curve, stairs. One way in, towards -Z."""
    def place(name, x, z, run_up, **sign):
        g.stop_at(name, x, z + run_up, **sign)
        return course.Place(g, name.capitalize(), x, z)

    course.table_top(place("table", 55, 40, 60))
    course.gap_jump(place("gap", 55, -65, 70, sign_ahead=30))
    g.stop_at("loop", 80, 110, sign_ahead=60)
    course.loop(g, "Loop", 80, -30)
    g.stop_at("pipe", 113, 75)
    course.pipe(g, "Pipe", 113, 50)
    course.tube(place("tube", 113, -45, 45, sign_side=-7))
    course.stairs(place("stairs", 145, 60, 50))
    course.rollers(place("rollers", 145, 15, 22, sign_ahead=6))
    course.spine(place("spine", 172, 55, 50, sign_side=8))
    g.stop_at("box", 172, 40, sign_side=6, sign_ahead=6)
    course.fun_box(g, "Box", 172, -5)
    g.stop_at("quarter", 140, 140, yaw=180, sign_side=8)
    course.quarter(course.Place(g, "Quarter", 140, 200, yaw=180), 80)
    course.bank(place("bank", 200, -80, 170, sign_ahead=30, sign_side=-8))


def rough_tracks(g, dice):
    """West: what the suspension has to swallow, and how steep the tyres will climb."""
    for name, x, shape in (("washboard", -50, course.washboard), ("twist", -62, course.twist),
                           ("logs", -74, lambda place: course.logs(place, dice))):
        g.stop_at(name, x, 60, sign_ahead=12, sign_side=-4.5)
        shape(course.Place(g, name.capitalize(), x, 40))
    g.stop_at("slope", -90, 60)
    course.side_slope(course.Place(g, "Slope", -90, 40), 30)
    g.stop_at("hills", -113, 90, sign_side=-10)
    course.hills(course.Place(g, "Hills", -119, 60), (20, 35, 50, 70))


def skid_pad(g):
    x, z = CIRCLE
    for i, (surface, radius) in enumerate(reversed(RINGS)):
        top = 0.012 * (i + 1)
        g.add("Ring_" + surface, kind="cylinder", position=[x, top - 0.05, z], size=[2 * radius, 0.1, 2 * radius], motion="static",
              props={"material": "ground/%s.daimat" % surface, "rigidbody.surface": surface})
    g.stop_at("circle", x + 30, z + 30, sign_ahead=10, sign_side=7)


def slalom(g):
    g.stop_at("slalom", 45, 205, sign_ahead=10, sign_side=6)
    for i in range(9):
        g.add("Cone%d" % i, position=[45, 0.38, 180 - 13 * i], size=[0.44, 0.76, 0.44], motion="dynamic",
              props={"node.asset": "models/traffic_cone.glb", "rigidbody.density": 40})


def crash_zone(g, dice):
    """Crates in a pyramid, a wall of blocks, barrels: light, heavy, rolling."""
    g.stop_at("crash", -110, 205, sign_ahead=12, sign_side=7)
    crate, paint_of = 1.0, lambda name: {"material": "ground/%s.daimat" % name}
    for level in range(4):
        for i in range(5 - level):
            for row in range(2):
                g.add("Crate%d_%d_%d" % (level, i, row), size=[crate] * 3, motion="dynamic",
                      position=[-110 + (i - (4 - level) / 2) * 1.04, crate * (level + 0.5), 172 - 1.04 * row],
                      props=dict(paint_of("log"), **{"rigidbody.density": 110}))
    for row in range(6):
        for i in range(8):
            shift = 0.4 if row % 2 else 0
            g.add("Block%d_%d" % (row, i), size=[0.78, 0.38, 0.38], motion="dynamic",
                  position=[-113 + 0.8 * i + shift, 0.19 + 0.385 * row, 150],
                  props=dict(paint_of("ramp" if (row + i) % 2 else "line"), **{"rigidbody.density": 500}))
    for i in range(14):
        g.add("Barrel%d" % i, kind="cylinder", size=[0.6, 0.9, 0.6], motion="dynamic",
              position=[-110 + (i % 5 - 2) * 0.95 + dice.uniform(-0.1, 0.1), 0.45, 130 - 1.0 * (i // 5)],
              props=dict(paint_of("pipe" if i % 2 else "stop"), **{"rigidbody.density": 90}))


def build():
    g, dice = Ground(), random.Random(7)
    g.library(os.path.join(HERE, "licences.json"))
    paint.materials(g)
    for metres in range(10, LANE_LENGTH, 10):
        paint.bake(g, "metres%d" % metres, paint.number(str(metres)))
    g.models(["traffic_cone"])
    shutil.copytree(os.path.join(HERE, "texts"), os.path.join(PROJECT, "assets", "Strings"), dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns("signs.json"))
    surroundings(g)
    lanes(g)
    skate_park(g)
    rough_tracks(g, dice)
    skid_pad(g)
    slalom(g)
    crash_zone(g, dice)
    g.stop_at("start", 0, 70)
    cars.add(g, "Car", [0, 0, 70])
    g.add("Camera", kind="camera", position=[0, 3, 78], look_at=[0, 1, 70], tag="MainCamera", props={"camera.fov": 62})
    g.behave("Car", "car.js", parts=("gauges.js", "measure.js"))
    g.starts_here("Proving Ground")
    g.stop()


if __name__ == "__main__":
    build()
    print("built", PROJECT)

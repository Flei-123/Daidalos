#!/usr/bin/env python3
"""Builds the night watch: two rooms and a yard with a locked door, a guard and
a way down into a cellar.

    examples/night_watch/build.py [OUT]           default: examples/night_watch/project
    examples/night_watch/build.py OUT --broken    the key is caged: nobody can win
    DAI_BIN=...                                   another build of `dai`
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
from project_builder import ProjectBuilder  # noqa: E402

WALL = [0.55, 0.5, 0.45]


class Scene(ProjectBuilder):
    def block(self, name, size, position, color=WALL, motion="static", script=None):
        self.add(name, size=size, position=position, color=color, motion=motion)
        if script:
            self.behave(name, script)

    def mark(self, name, position, script=None):
        """A named spot without a body: spawn points, posts, passages."""
        self.add(name, kind="empty", position=position)
        if script:
            self.behave(name, script)

    def behave(self, name, script):
        with open(os.path.join(HERE, "scripts", script)) as source:
            self.order("script.write", project=self.project, scene=self.scene, path=script,
                       source=source.read(), attach=name)

    def player_and_view(self, position):
        self.block("Player", [0.6, 1, 0.6], position, [0.9, 0.35, 0.2], "dynamic", "player.js")
        self.add("Camera", kind="camera", position=[0, 10, 12], look_at=[0, 0, 0], tag="MainCamera")
        self.add("Sun", kind="light", light="sun", look_at=[0.3, 0.8, 0.4], intensity=1.8)


def walls_along_x(scene, name, z, spans):
    for i, (x0, x1) in enumerate(spans):
        scene.block("%s%d" % (name, i), [x1 - x0, 3, 0.2], [(x0 + x1) / 2, 1.5, z])


def walls_along_z(scene, name, x, spans):
    for i, (z0, z1) in enumerate(spans):
        scene.block("%s%d" % (name, i), [0.2, 3, z1 - z0], [x, 1.5, (z0 + z1) / 2])


def build_house(out, broken):
    """West room with the way in, east room behind the locked door, a gate
    before the stairs; the yard with the key is south of z = 0."""
    scene = Scene(out, "scenes/main.daidalos")
    scene.block("Ground", [24, 1, 24], [0, -0.5, 0], [0.35, 0.4, 0.32])
    walls_along_x(scene, "Front", 0, [(-8, -4.8), (-3.2, 8)])
    walls_along_x(scene, "Back", -10, [(-8, 8)])
    walls_along_z(scene, "West", -8, [(-10, 0)])
    walls_along_z(scene, "East", 8, [(-10, 0)])
    walls_along_z(scene, "Middle", 0, [(-10, -5.8), (-4.2, 0)])
    walls_along_x(scene, "Inner", -7, [(0, 3.2), (4.8, 8)])
    scene.block("LockedDoor", [0.2, 3, 1.6], [0, 1.5, -5], [0.6, 0.2, 0.15], "kinematic", "door.js")
    scene.block("Gate", [1.6, 3, 0.2], [4, 1.5, -7], [0.25, 0.3, 0.45], "kinematic", "gate.js")
    scene.block("Lever", [0.3, 0.5, 0.2], [7, 0.9, -2], [0.2, 0.8, 0.3], script="lever.js")
    scene.block("Key", [0.3, 0.1, 0.15], [-9, 0.05, 8], [1, 0.8, 0.1], script="key.js")
    if broken:
        walls_along_x(scene, "CageNear", 7.2, [(-9.8, -8.2)])
        walls_along_x(scene, "CageFar", 8.8, [(-9.8, -8.2)])
        walls_along_z(scene, "CageLeft", -9.8, [(7.2, 8.8)])
        walls_along_z(scene, "CageRight", -8.2, [(7.2, 8.8)])
    scene.mark("Stairs", [4, 0.5, -8.8], "stairs.js")
    scene.mark("PostNorth", [9, 0, 2])
    scene.mark("PostSouth", [9, 0, 10])
    scene.block("Guard", [0.6, 1.2, 0.6], [9, 0.6, 2], [0.15, 0.15, 0.5], "dynamic", "guard.js")
    scene.player_and_view([-4, 0.5, 9])
    return scene


def build_cellar(out):
    scene = Scene(out, "scenes/cellar.daidalos")
    scene.block("Ground", [12, 1, 12], [0, -0.5, 0], [0.25, 0.24, 0.26])
    walls_along_x(scene, "North", -5, [(-5, 5)])
    walls_along_x(scene, "South", 5, [(-5, 5)])
    walls_along_z(scene, "West", -5, [(-5, 5)])
    walls_along_z(scene, "East", 5, [(-5, 5)])
    walls_along_x(scene, "Divider", 0, [(-5, 2)])
    scene.mark("Entry", [-3, 0.5, 3])
    scene.mark("WayOut", [-3, 0.5, -3], "wayout.js")
    scene.block("Medal", [0.3, 0.1, 0.3], [3, 0.05, 3], [0.9, 0.75, 0.2], script="medal.js")
    scene.player_and_view([-3, 0.5, 3])
    return scene


def build(out, broken=False):
    for scene in (build_house(out, broken), build_cellar(out)):
        scene.stop()


if __name__ == "__main__":
    arguments = [a for a in sys.argv[1:] if a != "--broken"]
    if len(arguments) > 1:
        sys.exit(__doc__)
    target = os.path.abspath(arguments[0]) if arguments else os.path.join(HERE, "project")
    build(target, "--broken" in sys.argv)
    print("built", target)

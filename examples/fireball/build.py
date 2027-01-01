#!/usr/bin/env python3
"""A yard of fuel drums that set each other off. The fireball is a particle shader the
project brings itself (assets/shaders/fireball.glsl, docs/EFFECTS.md).

    examples/fireball/build.py          DAI_BIN=... for another build of `dai`

Everything it writes lies in examples/fireball/project/.
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
from project_builder import ProjectBuilder  # noqa: E402

PROJECT = os.path.join(HERE, "project")
# where the drums stand on the yard; the first one is set off
DRUMS = [(-12, 0), (-8, 1.5), (-5, -2), (-1, 0.5), (1.5, 4), (3, -2.5), (6.5, 1), (10, -1), (11.5, 3.5)]
FIREBALL = {"emitter.look": "fireball", "emitter.enabled": 0, "emitter.rate": 0, "emitter.burst": 1,
            "emitter.life": 3.4, "emitter.lifeJitter": 0.0, "emitter.speed": 1.1, "emitter.speedJitter": 0.0,
            "emitter.spread": 0, "emitter.gravity": -0.06, "emitter.drag": 0.5, "emitter.turbulence": 0.0,
            "emitter.sizeStart": 2.5, "emitter.sizeEnd": 9.5, "emitter.alphaStart": 1.0,
            "emitter.alphaEnd": 0.0, "emitter.fadeIn": 0.02, "emitter.colorStart": [1, 1, 1],
            "emitter.colorEnd": [1, 1, 1], "emitter.glow": 1.0, "emitter.warmup": 0.0,
            "light.enabled": 0, "light.mode": 1, "light.intensity": 0.0, "light.range": 22.0,
            "light.color": [1.0, 0.52, 0.18]}
DUSK = ("sky=0.10,0.13,0.22 ground=0.05,0.045,0.04 ambient=0.7 exposure=1.1 fog=0.004 "
        "fog_color=0.10,0.11,0.16 shadow_extent=40")


def main():
    shutil.rmtree(PROJECT, ignore_errors=True)
    world = ProjectBuilder(PROJECT, "scenes/yard.daidalos")
    world.add("Ground", position=[0, -0.25, 0], size=[80, 0.5, 80], color=[0.16, 0.155, 0.15], motion="static")
    for i, (x, z) in enumerate(DRUMS):
        world.add("Drum_%02d" % i, kind="cylinder", position=[x, 0.65, z], size=[0.9, 1.3, 0.9],
                  color=[0.42, 0.05, 0.03], motion="static")
        world.add("Boom_%02d" % i, kind="fire", position=[x, 1.4, z], size=[0.1, 0.1, 0.1], props=dict(FIREBALL))
    world.add("Moon", kind="light", light="sun", rotation=[-38, 35, 0], intensity=0.9)
    world.add("Surroundings", kind="empty", props={"environment": DUSK})
    shutil.copy(os.path.join(HERE, "assets", "fireball.glsl"), os.path.join(world.folder("shaders"), "fireball.glsl"))
    shutil.copy(os.path.join(HERE, "chain.js"), os.path.join(world.folder("scripts"), "chain.js"))
    world.add("Chain", kind="empty", script="scripts/chain.js")
    shutil.copy(os.path.join(HERE, "chain.film"), os.path.join(world.project, "chain.film"))
    world.starts_here("Chain reaction")
    world.order("shader.build", project=PROJECT)
    world.stop()


if __name__ == "__main__":
    main()

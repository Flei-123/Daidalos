"""The crash: the rails are broken, the train is thrown off them and brings an arch of bulbs over
the road down. Only the start is given; where things end up is the physics' work."""
import random

import coaster
from dressing import KIT
from greybox import DARK, GARLAND, WARM, WOOD, attach
from film import camera, track, train

GAP = (752, 774)                        # samples of coaster.line() without rails: high up, west of the road
BREAK = GAP[0] * coaster.SPAN           # metres of line where they end
SPEED = 9.0                             # m/s of the train when it gets there
LEAD = 4.0                              # metres of whole rail the train still runs over, so the break is seen happening
LOOSE, LOOSE_PIECE = 6.0, 2.0           # metres of the gap that are still up when the train comes, and of one piece
JOLT = (0.0, 1.0, 0.0)                  # m/s the break adds to the way the train was going
SPARKS = 260                            # per second under each car while it grinds
ARCH = (0.0, 46.3)                      # x and z of the arch over the road
ARCH_SPAN, ARCH_HEIGHT = 10.0, 5.2
POLE_DENSITY, BEAM_DENSITY = 250, 150    # kg/m3; light enough that a car takes the whole arch along


def throw(hold, carried, velocity, twist):
    values = dict(zip(("cx", "cy", "cz"), carried), **dict(zip(("vx", "vy", "vz"), velocity)),
                  **dict(zip(("tx", "ty", "tz"), twist)))
    return attach("film_throw.js", hold=round(hold, 3), **{key: round(value, 2) for key, value in values.items()})


def add_wreck(place):
    """The three cars with the passenger, just before the break, and their sparks."""
    scripts = []
    heading = track.heading(BREAK)
    carried = [SPEED * part for part in heading]
    for number in range(train.CARS):
        velocity = [carried[0] + JOLT[0] + number * 0.3, carried[1] + JOLT[1] - number * 0.3,
                    carried[2] + JOLT[2] + 1.2 * (-1) ** number]
        twist = [2200 - number * 1300, 900 * (-1) ** number, -2600 + number * 1500]
        scripts.append(throw((LEAD + number * train.SPACING) / SPEED, carried, velocity, twist))
    train.add_cars(place, BREAK - LEAD, motion="dynamic", scripts=scripts)
    train.add_rider(place)
    for number in range(train.CARS):
        place.add("Sparks%d" % number, kind="sparks", parent="Car%d" % number, position=[0, -0.38, 0.9], size=[0.9, 0.1, 0.4],
                  props={"emitter.rate": SPARKS, "emitter.collide": 1, "emitter.speed": 4.5, "emitter.spread": 75,
                         "emitter.life": 0.9, "emitter.glow": 7, "emitter.stretch": 0.09,
                         "emitter.sizeStart": 0.022, "emitter.sizeEnd": 0.006,
                         "emitter.colorStart": [1.0, 0.45, 0.08], "emitter.colorEnd": [1.0, 0.1, 0.01]})
        place.add("SparkLight%d" % number, kind="light", parent="Car%d" % number, position=[0, -0.6, 0], intensity=3, range=8,
                  props={"light.color": [1.0, 0.55, 0.2], "light.flicker": 1.0})
    add_loose_rails(place)
    add_debris(place)


def add_loose_rails(place):
    """The first metres of the gap: rails and sleepers stay up until the train reaches them, then
    every piece gives way, one after the other."""
    dice = random.Random(5)
    for number in range(int(LOOSE / LOOSE_PIECE)):
        metres = BREAK + (number + 0.5) * LOOSE_PIECE
        hold = (LEAD + number * LOOSE_PIECE * 0.6) / SPEED
        pieces = [("LooseRail%d_%+d" % (number, side), [0.11, 0.13, LOOSE_PIECE - 0.05], side * coaster.GAUGE, 0.0,
                   "rail.daimat", DARK) for side in (-1, 1)]
        pieces.append(("LooseTie%d" % number, [1.9, 0.13, 0.16], 0.0, -0.3, "trestle.daimat", WOOD))
        for name, size, right, lower, material, color in pieces:
            velocity = [dice.uniform(-1.5, 2.5), dice.uniform(-2.5, 0.5), dice.uniform(-3, 0)]
            twist = [dice.uniform(-4, 4) for _ in range(3)]
            place.block(name, size, camera.beside(metres, right=right, up=-coaster.BELOW_CAR + lower), color,
                        motion="dynamic", rotation=track.rotation(metres),
                        script=throw(hold, [0, 0, 0], velocity, twist), props={"material": material})


def add_debris(place):
    """What the rails held: planks and bits of iron that go down with the train."""
    dice = random.Random(3)
    line = coaster.line()
    for number in range(16):
        metres = BREAK + dice.uniform(LOOSE, (GAP[1] - GAP[0]) * coaster.SPAN)
        x, y, z = track.point(metres)
        iron = number % 4 == 0
        size = [0.09, 0.09, 1.9] if iron else [1.5, 0.1, 0.18]
        velocity = [dice.uniform(1, 6), dice.uniform(-1, 4), dice.uniform(-8, 1)]
        twist = [dice.uniform(-8, 8) for _ in range(3)]
        place.block("Debris%d" % number, size, [x, y - coaster.BELOW_CAR - 0.3, z + dice.uniform(-0.8, 0.8)],
                    DARK if iron else WOOD, motion="dynamic", rotation=track.rotation(metres),
                    script=throw(LEAD / SPEED + dice.uniform(0.0, 0.25), [0, 0, 0], velocity, twist),
                    props={"material": "rail.daimat" if iron else "trestle.daimat"})


def add_falling_arch(place):
    """A welcome arch of bulbs over the road, under the flight of the train: two loose poles with a
    beam on them, so whatever hits it takes it down."""
    x, z = ARCH
    top = ARCH_HEIGHT
    for side in (-1, 1):
        place.block("ArchPole%+d" % side, [0.3, top, 0.3], [x + side * ARCH_SPAN / 2, top / 2, z], WOOD, motion="dynamic",
                    props={"material": "timber.daimat", "rigidbody.density": POLE_DENSITY})
    place.block("ArchBeam", [ARCH_SPAN + 0.4, 0.3, 0.3], [x, top + 0.15, z], WOOD, motion="dynamic",
                props={"material": "timber.daimat", "rigidbody.density": BEAM_DENSITY})
    scale = ARCH_SPAN / GARLAND
    for number, offset in enumerate((-0.2, 0.2)):
        for part, props in (("cable", {}), ("bulb", {"material": "bulb.daimat"})):
            place.model("ArchString%d_%s" % (number, part), KIT + "garland_street", [0, -0.15 - 0.45 * number, offset],
                        scale=scale, part=part, parent="ArchBeam", props=dict(props))
    place.add("ArchGlow", kind="light", parent="ArchBeam", position=[0, -0.8, 0.8], intensity=6, range=10,
              props={"light.color": WARM, "light.flicker": 0.8})

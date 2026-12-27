"""The fire after the crash: the moment a car strikes the snow and catches, and the wreck burning.
Positions are where the physics puts the cars (wreck.py); measure them again when the throw changes."""
from film import camera

SOOT = [0.04, 0.035, 0.035]             # wood and paint burn nearly black
SNOW_WHITE = [0.85, 0.9, 1.0]
# Where each fire burns (on the car, not beside it), its width, and whether it makes smoke. Several
# of different sizes at different heights, or the flames stand there as one square block.
FIRES = [((2.9, 0.55, 56.6), 1.7, True), ((3.7, 0.3, 57.3), 0.7, False), ((2.2, 0.85, 56.1), 0.6, False),
         ((7.6, 0.4, 58.3), 0.8, True), ((6.9, 0.3, 57.6), 0.45, False), ((4.9, 0.6, 50.6), 0.9, True)]
# Second of the hit shot: the first car strikes, then catches.
STRIKE, CATCHES = 0.3, 0.55
# Where the first car is at those seconds of the hit shot, measured in the simulation.
SLIDE = ((0.0, (-1.0, 2.6, 50.8)), (STRIKE, (-0.6, 1.2, 51.4)), (0.55, (0.1, 1.2, 52.3)),
         (0.9, (0.8, 1.0, 53.5)), (1.25, (1.6, 0.7, 54.6)))


def add_fires(place):
    """All out until a shot lights them."""
    for number, ((x, y, z), width, smokes) in enumerate(FIRES):
        place.add("Fire%d" % number, kind="fire", size=[width, 0.2, width * 0.6], position=[x, y, z],
                  props={"emitter.rate": 0, "emitter.warmup": 3, "light.intensity": 0, "light.range": 16,
                         "light.shadow": 1 if number == 0 else 0, "light.flicker": 0.5})
        if smokes:
            place.add("Smoke%d" % number, kind="smoke", size=[width * 0.6, 0.2, width * 0.5], position=[x, y + 1.3, z],
                      props={"emitter.rate": 0, "emitter.warmup": 5, "emitter.wind": [0.6, 0, 0.2],
                             "emitter.colorStart": SOOT, "emitter.colorEnd": SOOT})


def add_strike(place):
    """What the first car throws up where it lands, and the flames that take hold of it."""
    x, y, z = SLIDE[1][1]
    place.add("Spray", kind="dust", size=[1.4, 0.2, 1.4], position=[x, 0.2, z],
              props={"emitter.rate": 0, "emitter.speed": 8, "emitter.spread": 70, "emitter.gravity": 0.5,
                     "emitter.life": 1.3, "emitter.drag": 2.2, "emitter.sizeStart": 0.6, "emitter.sizeEnd": 2.2,
                     "emitter.alphaStart": 0.16, "emitter.softness": 1.2, "emitter.colorStart": SNOW_WHITE, "emitter.colorEnd": SNOW_WHITE})
    place.add("Clods", kind="snow", size=[1.2, 0.2, 1.2], position=[x, 0.25, z],
              props={"emitter.rate": 0, "emitter.speed": 9.5, "emitter.spread": 62, "emitter.gravity": 1,
                     "emitter.drag": 0.3, "emitter.life": 1.2, "emitter.sizeStart": 0.075, "emitter.sizeEnd": 0.05,
                     "emitter.warmup": 0, "emitter.collide": 1, "emitter.wind": [0, 0, 0]})
    place.add("Catch", kind="fire", size=[0.9, 0.2, 0.7], position=list(SLIDE[0][1]),
              props={"emitter.rate": 0, "emitter.warmup": 0, "light.intensity": 0, "light.range": 14,
                     "light.flicker": 0.6})


def _burst(node, start, seconds, rate):
    return "  %s.emitter.rate ease=hold 0:0 %.2f:%g %.2f:0\n" % (node, start, rate, start + seconds)


def strike_tracks(seconds):
    path = " ".join("%.2f:%.2f,%.2f,%.2f" % (at, x, y + 0.1, z) for at, (x, y, z) in SLIDE)
    return (_burst("Spray", STRIKE, 0.35, 280) + _burst("Clods", STRIKE, 0.35, 2200)
            + "  Catch.transform.position ease=linear %s\n" % path
            + "  Catch.emitter.rate 0:0 %.2f:0 %.2f:25 %.2f:80\n" % (CATCHES, CATCHES + 0.15, seconds)
            + "  Catch.light.intensity 0:0 %.2f:0 %.2f:26 %.2f:12 %.2f:20\n"
            % (CATCHES, CATCHES + 0.12, CATCHES + 0.35, seconds))


def fire_tracks(rate=90, light=14, grows=0.0):
    """Film tracks of the burning wreck; `grows`: seconds until it has reached its full size."""
    text = ""
    for number, (_, width, smokes) in enumerate(FIRES):
        full = [("Fire%d.emitter.rate" % number, rate * width / 2), ("Fire%d.light.intensity" % number, light * width / 2)]
        full += [("Smoke%d.emitter.rate" % number, 8 * width)] if smokes else []
        for name, value in full:
            # the fires further from the first one take a moment longer to catch
            text += camera.ramp(name, value * 0.3, value, grows * (1 + number * 0.12)) if grows else "  %s %g\n" % (name, value)
    return text


def put_out(names=("Catch",)):
    return "".join("  %s.emitter.rate 0\n  %s.light.intensity 0\n" % (name, name) for name in names)

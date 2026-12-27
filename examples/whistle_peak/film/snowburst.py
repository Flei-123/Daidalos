"""The snow a car throws up where it strikes: fine dust shot outwards in streaks, a low ring,
hard clods, and a thin mist that hangs behind them."""
SNOW_WHITE = [0.85, 0.9, 1.0]
DIRTY_SNOW = [0.3, 0.29, 0.28]          # clods carry road dirt; white ones read as sparks
# Leans the fountains the way the car slides (degrees about x and z), so the snow goes somewhere.
LEAN = [28, 0, -18]
BURST = 0.35                            # seconds the snow keeps coming out


def _grains(speed, spread, life, size, alpha, **more):
    props = {"emitter.speed": speed, "emitter.speedJitter": 0.75, "emitter.spread": spread, "emitter.life": life,
             "emitter.lifeJitter": 0.5, "emitter.sizeStart": size[0], "emitter.sizeEnd": size[1],
             "emitter.alphaStart": alpha, "emitter.alphaEnd": 0.0, "emitter.warmup": 0, "emitter.wind": [0, 0, 0],
             "emitter.colorStart": SNOW_WHITE, "emitter.colorEnd": SNOW_WHITE}
    props.update({"emitter." + key: value for key, value in more.items()})
    return props


# name: preset, box width, grains per second, properties
LAYERS = {
    "Spray": ("snow", 0.9, 9000, _grains(11.5, 55, 0.9, (0.05, 0.018), 0.9, drag=2.6, gravity=0.7, stretch=0.01)),
    "Ring": ("snow", 1.8, 4000, _grains(9, 88, 0.7, (0.042, 0.015), 0.8, drag=3.0, gravity=0.5, stretch=0.012)),
    "Clods": ("snow", 1.1, 450, _grains(8.5, 58, 1.2, (0.24, 0.11), 1.0, drag=0.4, gravity=1.0, stretch=0.004,
                                         collide=1, turbulence=0, colorStart=DIRTY_SNOW, colorEnd=DIRTY_SNOW)),
    "Mist": ("dust", 1.6, 260, _grains(6, 70, 1.0, (0.16, 1.3), 0.16, drag=3.2, gravity=0.15, softness=1.0))}

def add_snowburst(place, position):
    """All layers lie still until a shot sets them off."""
    for name, (preset, width, _, props) in LAYERS.items():
        place.add(name, kind=preset, size=[width, 0.2, width], position=position, rotation=LEAN,
                  props={"emitter.rate": 0, **props})


def burst_tracks(start):
    return "".join("  %s.emitter.rate ease=hold 0:0 %.2f:%g %.2f:0\n" % (name, start, rate, start + BURST)
                   for name, (_, _, rate, _) in LAYERS.items())

"""Life in main street: the lights wake, two garlands stumble, the bunting swings and the wind
drives snow past the camera and along the ground."""
import math

import films
from film import camera

# seconds into the shot at which the light reaches a group; early, the street must not stay dark
WAKE = {"StreetLights4": 0.15, "StreetLights3": 0.4, "StreetLights0": 0.7, "StreetLights1": 1.0,
        "StreetLights2": 1.4, "FilmLights4": 0.3, "FilmLights5": 0.5, "FilmLights0": 1.8,
        "FilmLights1": 2.2, "FilmLights2": 2.6, "FilmLights3": 3.0}
# seconds at which a garland that already burns drops out for a blink: the park is old
STUMBLES = {"FilmLights4": (2.4, 3.9), "StreetLights3": (3.3,)}
BLINK = 0.14
# the three strings of dress_street: swing in degrees, seconds per swing, phase
BUNTING = (("Bunting0", 24, 1.9, 0.0), ("Bunting1", 18, 2.3, 2.1), ("Bunting2", 14, 1.7, 4.0))
# name: preset, box, place, grains per second, wind
WEATHER = {"Flurry": ("snow", [10, 4, 14], [-2, 2.8, 15], 420, [2.6, -0.5, 0.8]),
           "Drift": ("dust", [2, 0.2, 14], [-5, 0.15, 12], 14, [2.2, 0.05, 0.3])}
LOOKS = {"Flurry": {"emitter.life": 4, "emitter.sizeStart": 0.028, "emitter.sizeEnd": 0.028},
         "Drift": {"emitter.life": 4, "emitter.sizeStart": 0.4, "emitter.sizeEnd": 1.4, "emitter.alphaStart": 0.09,
                   "emitter.colorStart": [0.85, 0.9, 1.0], "emitter.colorEnd": [0.85, 0.9, 1.0]}}


def add_weather(place):
    """Still until the street shot."""
    for name, (preset, box, position, _, wind) in WEATHER.items():
        place.add(name, kind=preset, size=box, position=position,
                  props={"emitter.rate": 0, "emitter.warmup": 4, "emitter.wind": wind, **LOOKS[name]})


def weather_tracks(on=True):
    return "".join("  %s.emitter.rate %g\n" % (name, weather[3] if on else 0) for name, weather in WEATHER.items())


def swing_tracks(seconds):
    return "".join(camera.keys(name + ".transform.rotation", seconds,
                               lambda at, d=degrees, p=period, f=phase: (d * math.sin(math.tau * at / p + f), 0, 0))
                   for name, degrees, period, phase in BUNTING)


def lamp_track(node, group):
    """The keys of one bulb or lamp of `group` in the street shot."""
    wakes = WAKE.get(group)
    if wakes is None:
        return films.burn(node)
    stumbles = STUMBLES.get(group, ())
    if not stumbles:
        return films.wake(node, wakes)
    on, off, target = (1, 0, ".light.enabled") if "light" in node else ("bulb.daimat", "bulb_off.daimat", ".material")
    blinks = " ".join("%.2f:%s %.2f:%s" % (at, off, at + BLINK, on) for at in stumbles)
    return "  %s%s ease=hold %s %s\n" % (node["name"], target, films.keys(wakes, on, off), blinks)

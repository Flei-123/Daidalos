"""Two lamps that travel with the close looks at the train: without them the cars are
silhouettes against the dusk. Warm like the strings of bulbs, cool like the sky."""
from greybox import WARM
from film import camera

DUSK = [0.45, 0.6, 1.0]
# name: colour, intensity, range
LAMPS = {"RideKey": (WARM, 7.0, 9.0), "RideRim": (DUSK, 9.0, 9.0)}


def add_ride_lights(place):
    for name, (color, intensity, reach) in LAMPS.items():
        place.add(name, kind="light", position=[0, 0, 0], intensity=intensity, range=reach,
                  props={"light.color": color, "light.enabled": 0})


def lit_tracks(seconds, key_at, rim_at):
    """`key_at` and `rim_at` give the places of the lamps at a second of the shot."""
    return "".join("  %s.light.enabled 1\n" % name + camera.keys(name + ".transform.position", seconds, at, step=0.1)
                   for name, at in (("RideKey", key_at), ("RideRim", rim_at)))


def dark_tracks():
    return "".join("  %s.light.enabled 0\n" % name for name in LAMPS)

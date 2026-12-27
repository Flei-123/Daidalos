"""The two scenes of the film: the park with the train on its rails, and the night it leaves them."""
from film import train, wall, wreck
from film.backdrop import film_set
from greybox import attach

PARK, CRASH = "film_park", "film_crash"
# Where the fires burn, measured from where the wreck comes to rest (x, y, z), and their width.
FIRES = [((8.6, 0.2, 56.5), 2.2), ((12.6, 0.2, 53.8), 1.4), ((3.0, 0.2, 50.2), 0.9)]
LOST_TV = (4.6, 0.24, 63.0)             # the one television that lies in the snow afterwards
EDGE = (-5.5, 0.0, 47.0)                # beyond the reach of the firelight
SOOT = [0.04, 0.035, 0.035]             # wood and paint burn nearly black


def build_park_scene(out):
    place = film_set(out, PARK)
    train.add_cars(place, 30.0)
    train.add_rider(place)
    wall.add_wall(place)
    return place


def build_crash_scene(out):
    place = film_set(out, CRASH, gap=wreck.GAP)
    wreck.add_wreck(place)
    wreck.add_falling_arch(place)
    add_fires(place)
    add_aftermath(place)
    return place


def add_fires(place):
    """Out until a shot lights them."""
    for number, ((x, y, z), width) in enumerate(FIRES):
        place.add("Fire%d" % number, kind="fire", size=[width, 0.2, width * 0.7], position=[x, y, z],
                  props={"emitter.rate": 0, "emitter.warmup": 3, "light.intensity": 0, "light.range": 16,
                         "light.shadow": 1 if number == 0 else 0, "light.flicker": 0.5})
        place.add("Smoke%d" % number, kind="smoke", size=[width, 0.2, width * 0.7], position=[x, y + 1.4, z],
                  props={"emitter.rate": 0, "emitter.warmup": 5, "emitter.wind": [0.6, 0, 0.2],
                         "emitter.colorStart": SOOT, "emitter.colorEnd": SOOT})


def add_aftermath(place):
    place.television("LostTV", list(LOST_TV), turn=14)
    place.mark("Words", [0, 0, 0], attach("film_words.js", screen="LostTV", words="Again?", at=7.2))
    place.models(["park/parade"])
    place.add("Edge", kind="empty", position=list(EDGE), rotation=[0, 35, 0],
              props={"node.asset": "models/parade.glb", "renderer.enabled": 0})

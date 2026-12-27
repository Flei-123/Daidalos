"""The two scenes of the film: the park with the train on its rails, and the night it leaves them."""
from film import blaze, finale, ride_lights, shore, street, train, wall, wreck
from film.backdrop import film_set
from greybox import attach

PARK, CRASH = "film_park", "film_crash"
LOST_TV = (4.6, 0.24, 63.0)             # the one television that lies in the snow afterwards
EDGE = (-9.5, 0.0, 53.5)                # beyond the reach of the firelight


def build_park_scene(out):
    place = film_set(out, PARK)
    shore.add_shore(place)
    train.add_cars(place, 30.0)
    train.add_rider(place)
    wall.add_wall(place)
    street.add_weather(place)
    ride_lights.add_ride_lights(place)
    return place


def build_crash_scene(out):
    place = film_set(out, CRASH, gap=wreck.GAP)
    wreck.add_wreck(place)
    wreck.add_falling_arch(place)
    blaze.add_fires(place)
    blaze.add_strike(place)
    add_aftermath(place)
    return place


def add_aftermath(place):
    place.television("LostTV", list(LOST_TV), turn=14)
    place.mark("Words", [0, 0, 0], attach("film_words.js", screen="LostTV", words="Again?", at=7.5))
    finale.add_sets(place, LOST_TV)
    place.models(["park/parade"])
    place.add("Edge", kind="empty", position=list(EDGE), rotation=[0, 35, 0],
              props={"node.asset": "models/parade.glb", "renderer.enabled": 0})

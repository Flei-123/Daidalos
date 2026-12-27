"""The set of the film: the park itself, from the same functions as the game, with the valley
and the lake around it. Film scenes are files of their own, so that cars, wreck and fires
never weigh on the scenes that are played."""
import math

import coaster
import place_park
from greybox import Place, attach
from surroundings import LAKE_SCENE, PARK_SNOWFALL, add_lake, add_surroundings

# Garlands the game does not have: the film's square and street shine more.
GARLANDS = [("FilmLights%d" % i, start, end) for i, (start, end) in enumerate((
    ([-14, 5.2, -37], [14, 5.2, -37]), ([-16, 5.6, -46], [-5, 5.6, -62]), ([16, 5.6, -46], [5, 5.6, -62]),
    ([-14, 5.4, -72], [14, 5.4, -72]), ([-12, 5.0, 24], [0, 6.2, 22]), ([12, 5.0, 24], [0, 6.2, 22])))]


# Strings from above the carousel out to the rim of the square, like the roof of a tent.
CAROUSEL, TENT_TOP, TENT_RIM, TENT_RADIUS, TENT_STRINGS = (0.0, -54.0), 7.6, 3.6, 17.0, 10


def add_tent(place):
    x, z = CAROUSEL
    for i in range(TENT_STRINGS):
        way = math.tau * i / TENT_STRINGS
        rim = [x + TENT_RADIUS * math.cos(way), TENT_RIM, z + TENT_RADIUS * math.sin(way)]
        place.bulbs("FilmTent%d" % i, [x, TENT_TOP, z], rim, lamp=4 if i % 2 else 0)


class FilmPlace(Place):
    """Its lamps burn from the start: the film keys them, and light.bake sees them lit."""

    def mark(self, name, position, script=None):
        super().mark(name, position, attach("lamps.js", always="true") if script and script.startswith("lamps.js") else script)


def film_set(out, name, gap=None):
    """A new film scene `name`; `gap` breaks the coaster's rails between two samples of its line."""
    place = FilmPlace(out, "scenes/%s.daidalos" % name)
    place_park.buildings(place)
    place.screen_star()
    place.daylight("valley")
    lake_ground = add_surroundings(place, PARK_SNOWFALL)
    add_lake(place, (0, 0))
    place.mark("CoasterLights", [0, 0, 0], "lamps.js")
    coaster.build(place, lake_ground, moved=(-LAKE_SCENE[0], -LAKE_SCENE[1]), lights="CoasterLights", gap=gap)
    for garland, start, end in GARLANDS:
        place.bulbs(garland, start, end, lamp=5)
    add_tent(place)
    return place

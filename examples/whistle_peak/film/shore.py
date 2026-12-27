"""The lake shore as the ride sees it: the sheds, furniture and station of the game's lake scene,
moved into the park's numbers, and the film's own strings of light along them."""
import random

from dress_lake import furnish_shore
from dressing import KIT
from surroundings import LAKE_SCENE

WEST, SOUTH = -LAKE_SCENE[0], -LAKE_SCENE[1]    # the lake scene's zero, in the park's numbers
SPAN = 13.0                                     # metres of one string
# z of a row of strings in the lake scene's numbers: behind the path, and at the water's edge.
ROWS = (("FilmPath", 3.5, 7), ("FilmWater", -12.6, 5))
SHEDS = (29, 72.5)
# Along the park's east hedge, which would stand there as one black wall.
HEDGE_X, HEDGE = 25.4, (-88.0, -58.0)


def add_shore(place):
    for i, x in enumerate(SHEDS):
        place.model("FilmShed%d" % i, KIT + "boat_shed", [WEST + x, 0, SOUTH + 7], turn=180)
    place.model("FilmStation", KIT + "coaster_station", [WEST + 99, 0, SOUTH - 2])
    furnish_shore(place, WEST, SOUTH)
    for name, z, lamp in ROWS:
        for i in range(8):
            start = WEST + i * SPAN
            place.bulbs("%sLights%d" % (name, i), [start, 3.4, SOUTH + z], [start + SPAN, 3.4, SOUTH + z], lamp=lamp if i % 2 else 0)
    add_trees(place)
    add_hedge_lights(place)


def add_trees(place):
    dice = random.Random(11)
    for i in range(34):
        x, z = dice.uniform(30, 138), dice.choice((dice.uniform(-49, -45), dice.uniform(-58, -54)))
        place.model("FilmShoreTree%d" % i, "trees/spruce_d_snow", [x, -0.1, z], turn=dice.uniform(0, 360),
                    scale=dice.uniform(0.6, 1.15))


def add_hedge_lights(place):
    north, south = HEDGE
    for i in range(3):
        start = north + i * (south - north) / 3
        place.bulbs("FilmHedgeLights%d" % i, [HEDGE_X, 3.1, start], [HEDGE_X, 3.1, start + (south - north) / 3], lamp=8)

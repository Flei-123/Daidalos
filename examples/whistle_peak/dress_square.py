"""The square with the carousel: horses, organ, stalls, the front of the theatre."""
import math

from dressing import BOARDS, KIT, PLASTER, SNOW_SKIN, drift_height, way_edges
from greybox import SNOW, TEAL, WARM

HORSES = ("white", "bay", "black")
HORSE_PLACES = [(4.6, 0), (3.25, 3.25), (0, 4.6), (-3.25, 3.25), (-4.6, 0), (-3.25, -3.25), (0, -4.6), (3.25, -3.25)]
INNER = 3.05                    # radius of the second row, whose horses are smaller
FENCE = 24.6                    # how far the railing stands from the middle
RIDGE = 1.5                     # how far the roof of the theatre rises, its front hides it
PATH = 3.2                      # half the width of what is still swept
SPRUCE = 7.0                    # metres of the model spruce_d


def dress_carousel(park, x, z, places):
    """`places`: where the poles of the outer row stand, from the middle. Horses run against the clock, as the ring turns."""
    park.model("CarouselBase", KIT + "carousel_base", [x, 0, z])
    park.model("CarouselTop", KIT + "carousel_roof", [0, 0, 0], parent="Carousel")
    park.mark("CarouselGlow", [x, 0, z], "lamps.js{flag=theatre}")
    park.lit("CarouselGlow", "carousel_bulbs", [0, 0, 0])
    for i in range(3):
        angle = math.tau * i / 3 + 0.5
        park.add("CarouselGlowLamp%d" % i, kind="light", position=[5.4 * math.cos(angle), 3.9, 5.4 * math.sin(angle)], intensity=9, range=11,
                 parent="CarouselGlow", props={"light.color": WARM})
    horses(park, "Horse", places, parent="Carousel")


def horses(place, name, places, middle=(0, 0), **more):
    """Both rows of horses around `middle`; `places` as in dress_carousel."""
    rows = [(px, pz, 0.98) for px, pz in places]
    rows += [(INNER * math.cos(a), INNER * math.sin(a), 0.80) for a in (math.tau * (i + 0.5) / len(places) for i in range(len(places)))]
    for i, (px, pz, scale) in enumerate(rows):
        ahead = 180 - math.degrees(math.atan2(pz, px))
        place.model("%s%d" % (name, i), KIT + "carousel_horse_" + HORSES[i * 5 % 3],
                    [middle[0] + px, 0.12 + 0.22 * (i * 3 % 5) / 4, middle[1] + pz], ahead, scale, **more)


def ring_drifts(place, name, middle):
    """Snow creeping over the edge of the paving around the carousel, open where the ways lead in and on."""
    for i in range(22):
        angle = math.tau * i / 22 + 0.14
        if abs(math.sin(angle)) < 0.93:
            place.model("%s%d" % (name, i), KIT + "snow_drift",
                        [middle[0] + 11.4 * math.cos(angle), drift_height(i), middle[1] + 11.4 * math.sin(angle)],
                        turn=-90 - math.degrees(angle), scale=0.95 + 0.12 * (i * 5 % 4))

def dress_square(park, north, south):
    """`north`, `south`: z of the theatre and of the end of main street."""
    ground(park, north, south)
    stalls(park)
    for side in (-1, 1):
        for i in range(16):
            park.model("Railing%d_%d" % (side, i), KIT + "iron_railing", [side * FENCE, 0, south - 1.7 - i * 3], turn=90 * side)
        for i in range(3):
            park.model("SideFence%d_%d" % (side, i), KIT + ("palisade_teal_worn" if (side, i) == (1, 1) else "palisade_teal"),
                       [side * (15.4 + i * 3.3), 0, south - 0.15], turn=180, scale=1.13)
    for i, (x, z, height) in enumerate([(-21.8, -35.5, 7.4), (22, -37, 6.2), (-22.4, -46.5, 5.4), (22.6, -60.5, 7.8), (-22.6, -61, 6.6),
                                        (22.2, -76.6, 5.8), (-21.6, -76.8, 7.0), (12.6, -34.6, 5.0), (-13.2, -34.4, 5.8)]):
        park.model("SquareTree%d" % i, "trees/spruce_d_snow", [x, -0.05, z], turn=i * 77, scale=height / SPRUCE)
    for i, (x, z, turn) in enumerate([(-9.2, -42.5, 30), (9.4, -64.5, 200), (12.2, -45.4, 80), (-11.5, -65.5, 10)]):
        park.model("SquareLamp%d" % i, KIT + "lamp_post", [x, 0, z], turn)
    for i, (recipe, x, z, turn) in enumerate([
            ("park_bench", 11.2, -50.2, -100), ("park_bench", 11.4, -57.6, -80), ("park_bench", -4.6, -43.9, 190), ("waste_bin", 10.9, -53.8, -90),
            ("waste_bin", -7.4, -76.4, 30), ("left_behind", 6.0, -44.9, 35), ("cafe_set", 14.2, -39.6, 200), ("cafe_set", 14.9, -66.6, 20),
            ("barrel_and_crate", -15.2, -70.2, 60), ("sledge", 8.4, -62.4, 140), ("loudspeakers", -12.5, -47.5, 60), ("loudspeakers", 12.8, -70.5, -130),
            ("poster_board", 6.6, -36.2, 200), ("snow_shovel", -3.0, -78.9, 8)]):
        park.model("SquareThing%d" % i, KIT + recipe, [x, 0, z], turn)


def ground(park, north, south):
    """A swept way around the carousel and on to the theatre; the snow has begun to take it back."""
    middle = -54
    with park.wearing({"material": "paving.daimat"}):
        park.ornament("SquareWay", [2 * PATH, 0.02, south - north], [0, 0.008, (north + south) / 2])
        park.ornament("SquareRing", [22, 0.02, 22], [0, 0.012, middle], kind="cylinder")
    ring_drifts(park, "RingDrift", (0, middle))
    ring = 10.6                             # the rows of the ways reach into the ring's, or the ruled corner between them shows
    way_edges(park, "WayIn", (0, south - 1.5), (0, middle + ring), PATH)
    way_edges(park, "WayOn", (0, middle - ring), (0, north + 2), PATH)
    for side in (-1, 1):
        for i in range(7):
            park.model("SquareBank%d_%d" % (side, i), KIT + "snow_bank", [side * (18.6 + 1.7 * (i * 3 % 4)), -0.1, south - 9 - i * 5.6],
                       turn=side * 90 + 25 * (i * 5 % 3), scale=0.9 + 0.15 * (i * 7 % 4))


def stalls(park):
    park.dress("Organ", KIT + "fair_organ", down=1.3)
    for number, recipe, turn in ((0, "kiosk_popcorn", 60), (1, "kiosk_ice", -55), (2, "kiosk_lots", -120), (3, "kiosk_popcorn", 125)):
        park.dress("Kiosk%d" % number, KIT + recipe, down=1.3, turn=turn)
    park.model("TV4Stand", KIT + "tv_stand", [10.5, 0, -46], turn=-150)
    park.model("TV5Stand", KIT + "tv_stand", [-5, 0.2, -79.4], turn=10)


def theatre_house(place, x, z):
    """What stands behind the front, for the eyes only: porch-high walls, a gabled roof. `z`: the outside of the front."""
    behind, depth, width, eaves = z - 5.6, 38, 29.6, 6.6
    with place.wearing(BOARDS):
        place.ornament("House", [width, eaves, depth], [x, eaves / 2, behind - depth / 2], TEAL)
        for side in (-1, 1):
            place.ornament("HouseFlank%d" % side, [width / 2 - 3.4, eaves, 5.4], [x + side * (width / 4 + 1.7), eaves / 2, behind + 2.7], TEAL)
        place.ornament("HouseOver", [6.8, eaves - 3.3, 5.4], [x, (eaves + 3.3) / 2, behind + 2.7], TEAL)
    slope = math.degrees(math.atan2(RIDGE, width / 2))
    with place.wearing(SNOW_SKIN):
        for side in (-1, 1):
            place.ornament("HouseRoof%d" % side, [math.hypot(width / 2, RIDGE) + 0.7, 0.35, depth + 6.2],
                           [x + side * (width / 4 + 0.2), eaves + RIDGE / 2, behind - depth / 2 + 2.6], SNOW, rotation=[0, 0, -side * slope])
    for side in (-1, 1):
        for i in range(4):
            place.model("HouseSide%d_%d" % (side, i), KIT + "theatre_wing", [x + side * (width / 2 + 0.1), 0, behind - 4.5 - i * 8.9], turn=90 * side, scale=1.05)
    with place.wearing(PLASTER):
        for i, along in enumerate((-11, -24)):
            place.ornament("HouseVent%d" % i, [1.1, 1.6, 1.1], [x + 3.5 - 7 * i, eaves + RIDGE, behind + along])


def dress_theatre(park, z):
    """`z`: the outside of the theatre's wall."""
    park.model("TheatreFront", KIT + "theatre_front", [0, 0, z])
    theatre_house(park, 0, z)
    for side in (-1, 1):
        for i in range(2):
            # two snow feet in turn, or the heaps line up
            wing = "theatre_wing_b" if (side, i) in ((-1, 1), (1, 0)) else "theatre_wing"
            park.model("TheatreWing%d_%d" % (side, i), KIT + wing, [side * (12.3 + i * 8.5), 0, z - 0.1])
    for i, (poster, x) in enumerate((("poster_dance", -6.48), ("poster_winter", -3.78), ("poster_coaster", 3.78), ("poster_dance", 6.48))):
        park.model("TheatrePoster%d" % i, KIT + poster, [x, 0.86, z + 0.23], scale=1.55, tilt=5 if i == 2 else 0)
    park.dress("TheatreDoor", KIT + "theatre_door", down=1.4)
    park.dress("TheatreLock", KIT + "whistle_lock")
    park.mark("CanopyLights", [0, 0, z], "lamps.js{flag=theatre}")
    park.lit("CanopyLights", "theatre_bulbs", [0, 0, 0])
    for side in (-1, 1):
        park.add("CanopyLamp%d" % side, kind="light", position=[side * 1.9, 2.7, 1.6], intensity=6, range=8, parent="CanopyLights",
                 props={"light.color": WARM})
    park.add("SignLamp", kind="light", position=[0, 4.3, 4.6], intensity=7, range=9, parent="CanopyLights", props={"light.color": WARM})

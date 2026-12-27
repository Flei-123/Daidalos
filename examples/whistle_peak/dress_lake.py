"""What stands on the lake shore, and the park as it looks from the coaster."""
import math
import random

import rides
from dressing import KIT, SHOP_HEIGHT, way_edges
from dress_square import HORSE_PLACES, horses, ring_drifts, theatre_house
from dress_street import EASTERN, WESTERN
from greybox import SNOW, WARM

BOATS = ("row_boat_cream", "row_boat", "row_boat_teal")
SWANS = [(33.5, -17.5, 200, 0), (36.4, -22, 160, 4), (46.2, -18.6, 215, 0), (47.5, -26, 120, -5), (26, -21, 250, 3), (60.5, -18.2, 170, 14)]
WATER_LINE = -0.85


SHORE_THINGS = [
            ("park_bench", 7, -4.5, 180), ("park_bench", 31, -4.8, 176), ("park_bench", 79, -5, 184), ("lamp_post", -1.5, 3.2, 0), ("lamp_post", 38, 3.2, 0),
            ("lamp_post", 62, -2.8, 0), ("lamp_post", 86, 3.2, 0), ("waste_bin", 9.2, -4.4, 180), ("waste_bin", 81.4, 3.6, 0), ("left_behind", 34.5, -8.4, 40),
            ("cafe_set", 50, 8.6, 200), ("cafe_set", 53.4, 9.8, 90), ("barrel_and_crate", 65.8, 8.8, 170), ("barrel_and_crate", 22.4, 9.2, 190),
            ("sledge", 5.4, 7.4, 120), ("loudspeakers", 1.5, 10.5, 200), ("loudspeakers", 57, -11.5, 20), ("snow_shovel", 34.9, 7.0, 180),
            ("poster_board", 80.5, 10.6, 190), ("kiosk_ice", 91.8, 11.2, 180), ("ladder_and_bulbs", 48.8, 11.6, 190)]


def furnish_shore(place, west=0.0, south=0.0):
    """Benches, lamp posts and what lies about on the shore, moved by `west` and `south` metres."""
    for i, (recipe, x, z, turn) in enumerate(SHORE_THINGS):
        place.model("ShoreThing%d" % i, KIT + recipe, [west + x, 0, south + z], turn)


def dress_shore(lake, shore, boats, televisions, jetty):
    dice = random.Random(4)
    for i in range(boats):
        lake.dress("Boat%d" % i, KIT + BOATS[i % 3], down=0.55)
    for i in range(37):
        x = -3 + i * 3.1
        if abs(x - jetty) > 2.2:
            lake.model("ShoreRail%d" % i, KIT + "iron_railing", [x, 0, shore + 0.25], turn=180 * (i % 2), scale=1.03)
    for i in range(36):
        lake.model("ShoreBank%d" % i, KIT + "snow_bank", [-5 + i * 3.4, -0.1, 14.6 + dice.uniform(-0.4, 0.5)], turn=180 * (i % 2) + dice.uniform(-9, 9),
                   scale=dice.uniform(1.1, 1.6))
        # the lake freezes from its edge: what lies in the shallow water would shine through
        lake.model("ShoreIce%d" % i, KIT + "ice_floes", [-6 + i * 3.5, WATER_LINE + 0.02, shore - 1.7 - dice.uniform(0, 0.8)], turn=dice.uniform(0, 360),
                   scale=dice.uniform(0.7, 0.95))
    way_edges(lake, "PathEdge", (0, 0), (100, 0), 1.5)
    dress_sheds(lake)
    lake.dress("Horn", KIT + "fog_horn")
    for i, (x, z, turn) in enumerate(televisions):
        lake.model("TV%dStand" % i, KIT + "tv_stand", [x, 0, z], turn=turn)
    for i, (x, z, turn, tilt) in enumerate(SWANS):
        lake.model("Swan%d" % i, KIT + "swan_boat", [x, WATER_LINE - abs(tilt) * 0.02, z], turn, 1.0, tilt=tilt)
    for i in range(26):
        lake.model("Ice%d" % i, KIT + "ice_floes", [-8 + i * 5.0 + dice.uniform(-2, 2), WATER_LINE, shore - 3.2 - dice.uniform(0, 4) - 7 * (i % 3)],
                   turn=dice.uniform(0, 360), scale=dice.uniform(0.7, 1.2))
    furnish_shore(lake)
    for i in range(12):
        x = (-7.5, 3, 18, 40.5, 47.5, 63.5, 82.5, 98.5, 106, 111.5, 114, -9)[i]
        lake.model("ShoreTree%d" % i, "trees/spruce_d_snow", [x, -0.1, 16.6 + dice.uniform(0, 1.6)], turn=i * 67, scale=dice.uniform(0.8, 1.25))


def dress_sheds(lake):
    for name, x in (("ShedAModel", 29), ("ShedBModel", 72.5)):
        lake.model(name, KIT + "boat_shed", [x, 0, 7], turn=180)
    lake.model("BoatSign", KIT + "sign_boats", [29, 3.55, 6.8], turn=180)
    lake.model("BoatSignB", KIT + "sign_boats", [72.5, 3.55, 6.8], turn=180, tilt=-5)
    lake.dress("ShedDoor", KIT + "gate_leaf_boats", down=1.3)
    lake.model("ShedBoat", KIT + "row_boat_teal", [26, 0.02, 10.2], turn=8)
    lake.model("ShedThings", KIT + "barrel_and_crate", [31.6, 0, 9.0], turn=-90)
    lake.lamp("ShedLamp", [29, 2.6, 10], 1.6, 6)


def dress_jetty(lake, x, shore):
    for i in range(6):
        lake.model("JettyPiece%d" % i, KIT + "jetty_piece", [x, 0, shore - 2.25 - i * 4.5], turn=180 * (i % 2))
    lake.model("JettyHeadModel", KIT + "jetty_head", [x, 0, shore - 31.4])
    lake.model("PumpHouseModel", KIT + "pump_house", [x, 0, shore - 27.2])
    lake.dress("Generator", KIT + "generator")
    lake.model("JettyLamp", KIT + "lamp_post", [x - 1.9, -0.05, shore - 25.6])


def dress_station(lake):
    lake.model("StationModel", KIT + "coaster_station", [99, 0, -2])
    lake.dress("CoasterCar", KIT + "coaster_car")
    lake.dress("Breaker", KIT + "breaker_box")
    lake.model("TunnelMouth", KIT + "tunnel_mouth", [52, 0, 25.5])


def far_park(lake, moved):
    """The park of the first scene, only what is seen of it from above, and its lights."""
    west, south = moved
    for side, houses in ((1, EASTERN), (-1, WESTERN)):
        for number, (ground, upper, *_) in enumerate(houses):
            at = [west + side * 6, south + 25 - number * 10]
            lake.model("FarShop%d_%d" % (side, number), KIT + ground, [at[0], 0, at[1]], turn=-90 * side)
            lake.model("FarUpper%d_%d" % (side, number), KIT + upper, [at[0], SHOP_HEIGHT, at[1]], turn=-90 * side)
            lake.model("FarString%d_%d" % (side, number), KIT + "garland_facade", [at[0] - side * 0.33, SHOP_HEIGHT - 0.1, at[1]], turn=-90 * side,
                       part="bulb", props={"material": "bulb.daimat"})
    for i in range(6):
        lake.model("FarGarland%d" % i, KIT + "garland_street", [west, 5.1, south + 24 - i * 9], part="bulb", props={"material": "bulb.daimat"})
    for i, (x, z, reach) in enumerate([(0, 15, 24), (0, -10, 24), (0, -54, 22), (0, -74, 16), (0, 36, 16)]):
        lake.lamp("FarLamp%d" % i, [west + x, 4.6, south + z], 26, reach, WARM)
    theatre_house(lake, west, south - 79.8)
    rides.add_rides(lake, moved)
    for name, recipe, x, z in (("Base", "carousel_base", 0, -54), ("Roof", "carousel_roof", 0, -54), ("Theatre", "theatre_front", 0, -79.8), ("Arch", "gate_sign", 0, 30.9)):
        lake.model("Far" + name, KIT + recipe, [west + x, 4.15 if name == "Arch" else 0, south + z])
    for name, recipe, x, y, z in (("Ring", "carousel_bulbs", 0, 0, -54), ("Canopy", "theatre_bulbs", 0, 0, -79.8), ("ArchBulbs", "gate_sign", 0, 4.15, 30.9)):
        lake.model("Far" + name, KIT + recipe, [west + x, y, south + z], part="bulb", props={"material": "bulb.daimat"})
    for i, (x, z, kiosk) in enumerate([(-18, -40, "popcorn"), (17, -42, "ice"), (19, -66, "lots"), (-17, -68, "popcorn")]):
        lake.model("FarKiosk%d" % i, KIT + "kiosk_" + kiosk, [west + x, 0, south + z], turn=math.degrees(math.atan2(-x, -54 - z)))
    for side in (-1, 1):
        lake.model("FarTower%d" % side, KIT + "gate_tower", [west + side * 3.2, 0, south + 30])
        for i in range(2):
            lake.model("FarWing%d_%d" % (side, i), KIT + "theatre_wing", [west + side * (12.3 + i * 8.5), 0, south - 79.9])
    horses(lake, "FarHorse", HORSE_PLACES, (west, south - 54))
    ring_drifts(lake, "FarRingDrift", (west, south - 54))
    with lake.wearing({"material": "paving.daimat"}):
        lake.ornament("FarStreet", [12.6, 0.04, 61], [west, -0.02, south])
        lake.ornament("FarRing", [22, 0.04, 22], [west, -0.015, south - 54], kind="cylinder")
    with lake.wearing({"material": "snow.daimat"}):
        lake.ornament("FarYards", [29, 0.04, 61], [west, -0.03, south], SNOW)
        lake.ornament("FarSquare", [54, 0.04, 58], [west, -0.03, south - 58], SNOW)
        lake.ornament("FarForecourt", [50, 0.04, 44], [west, -0.03, south + 52], SNOW)

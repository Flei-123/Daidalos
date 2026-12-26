"""What the houses of the main street look like, and what stands in front of them."""
from dressing import KIT, Front, shop, shop_lights

# From the gate to the carousel: ground floor, upper floor, sign, goods in the two windows.
EASTERN = [
    ("shopfront_red", "upper_gable", "sign_souvenirs", ("display_souvenirs", "display_toys")),
    ("shopfront_cream", "upper_flat_teal", "sign_toys", ("display_toys", "display_toys")),
    ("shopfront_wood", "upper_eaves", "sign_inn", ("display_souvenirs", "display_sweets")),
    ("shopfront_teal", "upper_flat_cream", "sign_photo", ("display_souvenirs", "display_souvenirs")),
    ("shopfront_cream", "upper_gable_red", "sign_milk", ("display_sweets", "display_sweets")),
    ("shopfront_red", "upper_eaves", "sign_games", ("display_toys", "display_souvenirs"))]
WESTERN = [
    ("shopfront_teal", "upper_eaves_red", "sign_ski", ("display_toys", "display_souvenirs")),
    ("shopfront_wood", "upper_gable", "sign_sweets", ("display_sweets", "display_sweets")),
    ("shopfront_red", "upper_flat_cream", "sign_music", ("display_souvenirs", "display_toys")),
    ("shopfront_open", "upper_gable_red", "sign_lost", ()),
    ("shopfront_teal", "upper_eaves", "sign_hats", ("display_souvenirs", "display_toys")),
    ("shopfront_wood", "upper_flat_teal", "sign_clocks", ("display_toys", "display_sweets"))]
# What the winters did to a house: (side, number from the gate on).
PANES = {(1, 2): ("panes_whole", "panes_boarded"), (-1, 0): ("panes_broken", "panes_whole"), (-1, 4): ("panes_boarded", "panes_whole"),
         (1, 4): ("panes_whole", "panes_broken")}
CROOKED = {(1, 3): 3.5, (-1, 2): -2.5, (1, 5): -4}         # degrees a sign has slipped
SIGNS_BELOW_WINDOWS = 0.84                  # share of its size a sign has where an upper floor leaves less room


def dress_street(park, half, gate, groups):
    """`groups`: name and place of the garland whose lights each row of houses shares, from the gate on."""
    for side, houses in ((1, EASTERN), (-1, WESTERN)):
        for number, (ground, upper, sign, goods) in enumerate(houses):
            middle = gate - number * 10 - 5
            front = Front(park, "House%d_%d" % (side, number), [side * half, middle], -90 * side)
            small = upper.startswith("upper_flat")
            shop(front, ground, upper, sign, goods, PANES.get((side, number), ("panes_whole", "panes_whole")),
                 crooked=CROOKED.get((side, number), 0), sign_scale=SIGNS_BELOW_WINDOWS if small else 1.0, sign_up=0.12 if small else 0.10)
            group, at = groups[number]
            shop_lights(front, group, at, 1 + (side < 0) + 2 * (number % 2))
    things(park, half)


def things(park, half):
    """Snow has kept what the last visitors walked past. All of it stands close to the walls."""
    for i, (x, z, turn) in enumerate([(-4.7, 21, 90), (4.7, 9, -90), (-4.7, -13, 90), (4.7, -21, -90)]):
        park.model("StreetLamp%d" % i, KIT + "lamp_post", [x, 0, z], turn)
    for i, z in enumerate((25.5, 0.5, -11.5, -26)):
        park.model("Cables%d" % i, KIT + "cables", [0, 5.9 + 0.3 * (i % 2), z], scale=half / 6)
    for i, z in enumerate((20.5, 1.5, -19)):
        park.model("Bunting%d" % i, KIT + "bunting", [0, 5.3, z], scale=half / 6)
    for i, z in enumerate((-7.1, -8.95)):
        park.model("StreetBench%d" % i, KIT + "park_bench", [4.95, 0, z], turn=-90)
    for i, (recipe, x, z, turn) in enumerate([
            ("barrel_and_crate", -5.2, 17.4, 80), ("barrel_and_crate", 5.25, -13.2, -100), ("sledge", -5.35, 12.2, 70),
            ("waste_bin", 5.2, 19.6, -90), ("waste_bin", -5.2, -18.9, 90), ("park_bench", -5.1, 26.2, 90),
            ("snow_drift", -5.2, 8.6, 88), ("snow_drift", 5.2, 24.3, -92), ("snow_drift", 5.1, -4.0, -90), ("snow_drift", -5.2, -24.0, 92),
            ("loudspeakers", 5.45, 0.1, -90), ("loudspeakers", -5.45, -20.0, 90),
            ("cafe_set", 4.55, 6.3, -75), ("ladder_and_bulbs", -4.75, 3.2, 90), ("left_behind", -4.0, -25.2, 128), ("snow_shovel", 5.45, 16.6, -84)]):
        park.model("Thing%d" % i, KIT + recipe, [x, 0, z], turn)
    for tv, x, z, turn in ((2, half - 0.45, 14, -90), (3, half - 0.45, -16, -90)):
        park.model("TV%dStand" % tv, KIT + "tv_stand", [x, 0, z], turn)


def street_end(park, z):
    for side in (-1, 1):
        for i in range(4):
            park.model("EndFence%d_%d" % (side, i), KIT + ("palisade_teal_worn" if (side, i) == (-1, 0) else "palisade_teal"), [side * (3.75 + i * 3.3), 0, z + 0.2], scale=1.13)
        park.model("EndPoster%d" % side, KIT + ("poster_dance" if side > 0 else "poster_coaster"), [side * 5.2, 1.0, z + 0.33], scale=1.2)
    park.dress("Cart", KIT + "almond_cart", down=0.55)
    park.model("EndSign", KIT + "sign_carousel", [0, 3.12, z + 0.35], scale=0.95)
    park.model("EndIce", KIT + "icicles_b", [0, 3.14, z + 0.42], scale=1.6)
    park.dress("StreetGate", KIT + "street_gate", down=1.5)
    park.dress("StreetLock", KIT + "whistle_lock")
    park.dress("Poster", KIT + "poster_tune", down=0.7, scale=1.4)


def dress_office(park, west, north, south):
    """Lost property: shelves full of what was left behind."""
    middle = (north + south) / 2
    park.dress("OfficeDoor", KIT + "office_door", down=1.1, turn=90)
    for level in range(3):
        for i in range(4):
            park.model("Lost%d_%d" % (level, i), KIT + "lost_things", [west + 0.55, 0.35 + level * 0.62, middle - 2.9 + i * 1.9],
                       turn=90, scale=0.95 - 0.05 * ((i + level) % 3))
    park.dress("Whistle", KIT + "brass_whistle", scale=1.6)

"""Places 1 to 3: the road and the gate, main street, the carousel. South to north."""
from greybox import CREAM, DARK, FLOOR, KEY, RED, SNOW, TEAL, WALL, WOOD, Place

GATE, STREET_END, SQUARE_END = 30, -30, -80     # z of the three fronts
HALF_STREET = 6
SHOPS = 6                                       # on either side, 10 m each


def build(out):
    park = Place(out, "scenes/park.daidalos")
    road_and_gate(park)
    main_street(park)
    carousel_square(park)
    park.inhabitants([0, 60])
    return park


def road_and_gate(park):
    park.ornament("Mountain", [500, 0.2, 500], [0, -0.6, 0], SNOW)
    park.floor("Road", -20, 20, GATE, 72, SNOW)
    park.block("Asphalt", [6, 0.02, 42], [0, 0.01, 51], FLOOR)
    for side in (-1, 1):
        park.wall("Bank%d" % side, [side * 14, GATE], [side * 14, 72], 2.5, color=SNOW)
    park.wall("RoadBlock", [-14, 72], [14, 72], 2.5, color=DARK)
    park.block("BusStop", [3, 0.1, 1.4], [-6.5, 2.4, 50], TEAL)
    park.block("BusStopBack", [3, 2.4, 0.1], [-6.5, 1.2, 49.3], TEAL)
    park.block("Bench", [2, 0.45, 0.5], [-6.5, 0.22, 49.7], WOOD)
    park.thing("BoothKey", [0.25, 0.06, 0.12], [-6.1, 0.48, 49.7], "key.js", KEY, item="booth key")
    # front of the park, the gate in its middle
    park.wall("Front", [-14, GATE], [14, GATE], 3.2, gaps=[(11.8, 4.4)], color=RED, lintel=3.2)
    park.block("Arch", [9, 1.2, 0.5], [0, 4.6, GATE], TEAL)
    for x in (-3.2, 3.2):
        park.block("ArchPost%+d" % x, [0.8, 5, 0.8], [x, 2.5, GATE], RED)
    park.door("ParkGate", [4.4, 2.8, 0.15], [0, 1.4, GATE - 0.4], [-4.3, 0, 0], DARK, "gate.js", flag="gate")
    park.bulbs("ArchLights", [-4.2, 5.6, GATE + 0.5], [4.2, 5.6, GATE + 0.5], 9, flag="gate")
    # ticket booth: the door looks to the road, the television out of the side window
    park.room("Booth", 5.2, 8.6, GATE + 0.3, GATE + 3.7, 2.7, RED, south=[(0.5, 1.1)])
    park.door("BoothDoor", [1.1, 2.2, 0.12], [6.25, 1.1, GATE + 3.95], [1.2, 0, 0], WOOD, needs="booth key")
    park.thing("GateLever", [0.15, 0.5, 0.2], [7, 1.1, GATE + 0.65], "lever.js", flag="gate")
    park.television("TV0", [4.6, 1.5, GATE + 2.6], turn=20)
    park.note(2, [8, 0.95, GATE + 1.2])
    park.block("BoothDesk", [0.9, 0.9, 1.6], [8, 0.45, GATE + 1.5], WOOD)
    park.pin(1, [8.3, 0.1, GATE + 5])


def shop_front(park, side, number, middle):
    """A front with a window, its house behind it as one block."""
    x = side * HALF_STREET
    color = [RED, CREAM, TEAL][number % 3]
    height = 5.5 + (number * 7 % 3) * 0.8
    park.block("Shop%d_%d" % (side, number), [8, height, 9.8], [x + side * 4, height / 2, middle], WALL)
    park.ornament("Awning%d_%d" % (side, number), [1, 0.12, 7], [x - side * 0.5, 2.7, middle], color)
    park.ornament("Window%d_%d" % (side, number), [0.06, 1.6, 6], [x - side * 0.02, 1.5, middle], DARK)


def lost_property(park, north, south):
    """The one shop with an inside: a counter, shelves, the whistle."""
    west, east = -HALF_STREET - 8, -HALF_STREET
    park.room("Office", west, east, north + 0.2, south - 0.2, 3.2, CREAM, east=[(4, 1.4)])
    park.door("OfficeDoor", [0.12, 2.2, 1.4], [east + 0.25, 1.1, north + 4.9], [0, 0, 1.5], TEAL)
    park.block("Counter", [0.8, 1, 5], [west + 3.6, 0.5, (north + south) / 2 + 1], WOOD)
    park.block("Shelf", [0.5, 2.2, 8], [west + 0.5, 1.1, (north + south) / 2], WOOD)
    park.thing("Whistle", [0.2, 0.1, 0.1], [west + 3.8, 1.06, (north + south) / 2], "key.js", KEY, item="whistle",
               text="@take.whistle")
    park.note(1, [west + 3.6, 1.02, (north + south) / 2 + 2])
    park.pin(2, [west + 1, 0.1, north + 0.6])
    park.lamp("OfficeLamp", [west + 4, 2.7, (north + south) / 2], 4, 8)
    park.television("TV1", [west + 1.1, 1.7, north + 1.4], turn=60)


def main_street(park):
    park.floor("Street", -HALF_STREET - 8.5, HALF_STREET + 8.5, STREET_END, GATE, FLOOR)
    for number in range(SHOPS):
        south = GATE - number * 10
        shop_front(park, 1, number, south - 5)
        if number == 3:
            lost_property(park, south - 10, south)
        else:
            shop_front(park, -1, number, south - 5)
    park.television("TV2", [HALF_STREET - 0.35, 1.5, 14], turn=-90)
    park.television("TV3", [HALF_STREET - 0.35, 1.5, -16], turn=-90)
    # from the office on, the light runs down the street
    for i, z in enumerate((-4, -14, -24)):
        after = {"after": "StreetLights%d" % (i - 1)} if i else {}
        park.bulbs("StreetLights%d" % i, [-HALF_STREET, 4.6, z], [HALF_STREET, 4.6, z], 9, **after)
    for i, z in enumerate((6, 16)):
        park.bulbs("StreetLights%d" % (3 + i), [-HALF_STREET, 4.6, z], [HALF_STREET, 4.6, z], 9,
                   after="StreetLights%d" % (0 if i == 0 else 3))
    park.lamp("DimLantern", [-3, 3.4, 20], 3, 12)
    park.block("Cart", [1.6, 1.1, 2.4], [3.6, 0.55, 3], WOOD)
    park.block("Benches", [0.5, 0.45, 3], [4.8, 0.22, -8], WOOD)
    park.pin(3, [3.6, 1.16, 3])
    # the street gate: no handle, a poster beside it
    park.wall("StreetWall", [-14, STREET_END], [14, STREET_END], 4, gaps=[(12, 4)], color=TEAL, lintel=3)
    park.door("StreetGate", [4, 3, 0.15], [0, 1.5, STREET_END + 0.3], [4.1, 0, 0], DARK, "gate.js", flag="street")
    park.thing("StreetLock", [0.4, 0.4, 0.2], [2.6, 1.6, STREET_END + 0.25], "lock.js", tune="sl", knows="street tune",
               flag="street")
    park.thing("Poster", [1, 1.4, 0.06], [-3.6, 1.6, STREET_END + 0.2], "clue.js", tune="sl", item="street tune",
               text="@use.look", sound="poster")


def carousel_square(park):
    park.floor("Square", -26, 26, SQUARE_END - 6, STREET_END, SNOW)
    for side in (-1, 1):
        park.wall("Hedge%d" % side, [side * 25, SQUARE_END], [side * 25, STREET_END], 2.6, color=[0.16, 0.26, 0.2])
        park.wall("Wing%d" % side, [side * 14, STREET_END], [side * 25, STREET_END], 2.6, color=[0.16, 0.26, 0.2])
    carousel(park, 0, -54)
    park.block("Organ", [2.6, 2.6, 1], [-9.5, 1.3, -54], RED, rotation=[0, 90, 0])
    park.thing("OrganPipes", [0.2, 1, 1.6], [-8.9, 1.5, -54], "clue.js", tune="lssl", item="organ tune", text="@use.listen")
    park.lamp("OrganLamp", [-8, 3, -54], 4, 8)
    for i, (x, z) in enumerate([(-18, -40), (17, -42), (19, -66), (-17, -68)]):
        park.block("Kiosk%d" % i, [3, 2.6, 3], [x, 1.3, z], [RED, TEAL, CREAM, RED][i])
        park.block("KioskRoof%d" % i, [3.8, 0.3, 3.8], [x, 2.75, z], DARK)
    for i, (x, z) in enumerate([(-22, -52), (22, -54), (-21, -74), (21, -75), (10, -36), (-10, -36)]):
        park.block("Trunk%d" % i, [0.4, 2, 0.4], [x, 1, z], WOOD, kind="cylinder")
        park.ornament("Crown%d" % i, [2.8, 5, 2.8], [x, 4, z], [0.16, 0.26, 0.2], kind="cylinder")
    park.television("TV4", [10.5, 1.7, -46], turn=-150)
    park.block("ScreenPost4", [0.3, 1.4, 0.3], [10.5, 0.7, -46], DARK)
    park.television("TV5", [-5, 1.9, SQUARE_END + 0.6], turn=10)
    park.pin(4, [18.2, 0.1, -68.2])
    # the theatre, its door the only way on
    park.wall("Theatre", [-25, SQUARE_END], [25, SQUARE_END], 8, gaps=[(23.4, 3.2)], color=WALL, lintel=2.8)
    park.block("TheatreSign", [8, 1.4, 0.3], [0, 4.2, SQUARE_END + 0.4], RED)
    park.door("TheatreDoor", [3.2, 2.8, 0.15], [0, 1.4, SQUARE_END - 0.35], [3.3, 0, 0], RED, "gate.js", flag="theatre")
    park.thing("TheatreLock", [0.4, 0.4, 0.2], [2.4, 1.6, SQUARE_END + 0.3], "lock.js", tune="lssl", knows="organ tune",
               flag="theatre")
    park.room("Porch", -3, 3, SQUARE_END - 5, SQUARE_END - 0.4, 3, DARK, south=[(1.4, 3.2)])
    park.mark("TheatreDoorway", [0, 0.45, SQUARE_END - 3.2], "passage.js{to=theatre,spawn=Foyer,radius=1.5}")
    park.bulbs("TheatreLights", [-4, 5.4, SQUARE_END + 0.8], [4, 5.4, SQUARE_END + 0.8], 9, flag="theatre")


def carousel(park, x, z):
    """A ring of horses that turns, over a platform that does not have to."""
    park.block("Platform", [14, 0.1, 14], [x, 0.05, z], WOOD, kind="cylinder")
    park.block("Hub", [2.4, 4.6, 2.4], [x, 2.3, z], CREAM, kind="cylinder")
    park.block("CarouselRoof", [15, 0.7, 15], [x, 4.9, z], RED, kind="cylinder")
    park.mark("Carousel", [x, 0, z], "carousel.js")
    for i, (px, pz) in enumerate([(4.6, 0), (3.25, 3.25), (0, 4.6), (-3.25, 3.25), (-4.6, 0), (-3.25, -3.25), (0, -4.6), (3.25, -3.25)]):
        park.ornament("Pole%d" % i, [0.06, 4.5, 0.06], [px, 2.3, pz], KEY, parent="Carousel")
        park.ornament("Horse%d" % i, [0.4, 0.6, 1.2], [px, 1.1, pz], [CREAM, TEAL][i % 2], parent="Carousel",
                      rotation=[0, -45 * i, 0])
    # wide wet prints, far too large for a visitor
    for i, (px, pz) in enumerate([(6.2, 1), (5.9, 2.4), (5, 3.6), (3.9, 4.6)]):
        park.ornament("Print%d" % i, [0.34, 0.02, 0.5], [x + px, 0.11, z + pz], DARK, rotation=[0, -20 * i, 0])
    park.bulbs("CarouselLights", [x - 6, 4.4, z + 5], [x + 6, 4.4, z + 5], 11, flag="theatre")

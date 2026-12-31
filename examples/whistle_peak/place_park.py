"""Places 1 to 3: the road and the gate, main street, the carousel. South to north."""
import coaster
import rides
from dress_road import dress_road, front_lights
from dress_square import HORSE_PLACES, dress_carousel, dress_square, dress_theatre
from dressing import CARPET, PAPER
from dress_street import dress_office, dress_street, street_end
from greybox import CREAM, DARK, FLOOR, KEY, RED, SNOW, TEAL, WALL, WOOD, Place
from surroundings import LAKE_SCENE, PARK_SNOWFALL, add_surroundings

GATE, STREET_END, SQUARE_END = 30, -30, -80     # z of the three fronts
HALF_STREET = 6
SHOPS = 6                                       # on either side, 10 m each


def build(out):
    park = Place(out, "scenes/park.daidalos")
    buildings(park)
    errands(park)
    park.inhabitants([0, 60], light="valley")
    park.glimpse("Seen0", [4.6, STREET_END + 1.4], watched_from=[-4.5, -5], after="+whistle", flees=10)
    park.glimpse("Seen1", [11.5, -58], watched_from=[-8, -54], after="+organ tune", stays=2)
    ground = add_surroundings(park, PARK_SNOWFALL)
    coaster.build(park, ground, moved=(-LAKE_SCENE[0], -LAKE_SCENE[1]))
    return park


def errands(park):
    """What has to be found and put together on the way to the theatre; the film does without."""
    park.spot("LeverHandle", [-6.8, 0.5, GATE + 1.1], "search.js", item="lever handle", text="@use.bench")
    park.spot("StreetTuneEnd", [2.72, 1.0, 3], "clue.js", size=(0.14, 0.2, 0.4), tune="ls", item="street tune end",
              text="@use.look", sound="poster", part="@part.second")
    park.spot("OrganSwitch", [-16.4, 1.2, -40], "lever.js", size=(0.2, 0.4, 0.2), flag="organ wind", text="@use.switch")
    park.spot("OrganTuneEnd", [17.4, 1.2, -66], "clue.js", size=(0.14, 0.4, 0.4), tune="sl", item="organ tune end",
              text="@use.look", sound="sign", part="@part.second")
    park.scare("LanternScare", [3, 1, 6], "+street tune end", radius=20, lamp="DimLantern", words="@scare.shutter")


def buildings(park):
    """What stands in the park, without anybody in it; the film sets itself up on the same."""
    road_and_gate(park)
    main_street(park)
    carousel_square(park)
    rides.add_rides(park)


def road_and_gate(park):
    with park.wearing({"material": "snow.daimat"}):
        park.floor("Road", -25, 25, GATE, 72, SNOW)
    with park.wearing({"material": "road.daimat"}):
        park.ornament("Asphalt", [6, 0.02, 42], [0, 0.01, 51], FLOOR)
    with park.wearing(park.HIDDEN):
        for side in (-1, 1):
            park.wall("Bank%d" % side, [side * 14, GATE], [side * 14, 72], 2.5, color=SNOW)
        park.wall("RoadBlock", [-14, 72], [14, 72], 2.5, color=DARK)
        park.block("BusStopBack", [3, 2.4, 0.1], [-6.5, 1.2, 49.3], TEAL)
        park.block("Bench", [2, 0.45, 0.5], [-6.5, 0.22, 49.7], WOOD)
        park.thing("BoothKey", [0.25, 0.06, 0.12], [-6.1, 0.48, 49.7], "key.js", KEY, item="booth key")
        # front of the park, the gate in its middle
        park.wall("Front", [-14, GATE], [14, GATE], 3.2, gaps=[(11.8, 4.4)], color=RED, lintel=3.2)
        for x in (-3.2, 3.2):
            park.block("ArchPost%+d" % x, [1.3, 5, 1.3], [x, 2.5, GATE], RED)
        park.door("ParkGate", [4.4, 2.8, 0.15], [0, 1.4, GATE - 0.4], [-4.3, 0, 0], DARK, "gate.js", flag="gate")
        # ticket booth: the door looks to the road, the television stands on its counter
        park.room("Booth", 5.2, 8.6, GATE + 0.3, GATE + 3.7, 2.7, RED, south=[(0.5, 1.1)])
        park.door("BoothDoor", [1.1, 2.2, 0.12], [6.25, 1.1, GATE + 3.95], [1.2, 0, 0], WOOD, needs="booth key")
        park.thing("GateLever", [0.15, 0.5, 0.2], [7, 1.1, GATE + 0.65], "lever.js", flag="gate", needs="lever handle",
                   locked="@locked.lever")
    park.television("TV0", [4.72, 1.45, GATE + 1.6], turn=-30)
    park.note(2, [8, 0.95, GATE + 1.2])
    park.pin(1, [9.2, 0.1, GATE + 0.7])
    park.lamp("BoothLamp", [6.9, 2.4, GATE + 2], 2.2, 4.5)
    dress_road(park, GATE)
    park.litter("RoadLitter", [0, GATE + 1], [0, 62], 9, 0.76, seed=5)
    front_lights(park, GATE)


def lost_property(park, north, south):
    """The one shop with an inside: a counter, shelves, the whistle."""
    west, east = -HALF_STREET - 8, -HALF_STREET
    with park.wearing({"material": "timber.daimat"}):
        park.ornament("OfficeFloor", [7.4, 0.04, 9.2], [west + 3.9, 0.01, (north + south) / 2], WOOD)
        park.room("Office", west, east - 0.3, north + 0.2, south - 0.2, 3.2, CREAM, east=[(4, 1.4)])
        park.block("Counter", [0.8, 1, 5], [west + 3.6, 0.5, (north + south) / 2 + 1], WOOD)
        park.block("Shelf", [0.5, 2.2, 8], [west + 0.25, 1.1, (north + south) / 2], WOOD)
    with park.wearing(park.HIDDEN):
        park.door("OfficeDoor", [0.12, 2.2, 1.4], [east - 0.16, 1.1, north + 4.9], [0, 0, 1.5], TEAL)
        park.thing("Whistle", [0.2, 0.1, 0.1], [west + 3.8, 1.06, (north + south) / 2], "key.js", KEY, item="whistle",
                   text="@take.whistle")
    park.note(1, [west + 3.6, 1.02, (north + south) / 2 + 2])
    park.pin(2, [west + 1, 0.1, north + 0.6])
    park.lamp("OfficeLamp", [west + 4, 2.45, (north + south) / 2], 9, 9)
    park.television("TV1", [west + 1.1, 1.7, north + 1.4], turn=60)
    dress_office(park, west, north, south)


def main_street(park):
    with park.wearing({"material": "paving.daimat"}):
        park.floor("Street", -HALF_STREET - 8.5, HALF_STREET + 8.5, STREET_END, GATE, FLOOR)
    for number in range(SHOPS):
        south = GATE - number * 10
        for side in (-1, 1):
            if side < 0 and number == 3:
                lost_property(park, south - 10, south)
                continue
            with park.wearing(park.HIDDEN):
                park.block("Shop%d_%d" % (side, number), [8, 5.5, 9.8], [side * (HALF_STREET + 4), 2.75, south - 5])
    park.television("TV2", [HALF_STREET - 0.45, 1.47, 14], turn=-90)
    park.television("TV3", [HALF_STREET - 0.45, 1.47, -16], turn=-90)
    # from the office on, the light runs down the street
    garlands = {}
    for name, z, after in (("StreetLights0", -4, None), ("StreetLights1", -14, "StreetLights0"), ("StreetLights2", -24, "StreetLights1"),
                           ("StreetLights3", 6, "StreetLights0"), ("StreetLights4", 16, "StreetLights3")):
        park.bulbs(name, [-HALF_STREET, 5.1, z], [HALF_STREET, 5.1, z], **({"after": after} if after else {}))
        garlands[name] = (name, [0, 5.1, z])
    dress_street(park, HALF_STREET, GATE, [garlands["StreetLights%d" % i] for i in (4, 4, 3, 0, 1, 2)])
    park.lamp("DimLantern", [-4.2, 2.6, 21], 3, 12, light_flicker=0.2)
    with park.wearing(park.HIDDEN):
        park.block("Cart", [1.6, 1.1, 2.4], [3.6, 0.55, 3], WOOD)
        park.block("Benches", [0.5, 0.45, 3.6], [4.9, 0.22, -8], WOOD)
        # the street gate: no handle, a poster beside it
        park.wall("StreetWall", [-14, STREET_END], [14, STREET_END], 4, gaps=[(12, 4)], color=TEAL, lintel=3)
        park.door("StreetGate", [4, 3, 0.15], [0, 1.5, STREET_END + 0.3], [4.1, 0, 0], DARK, "gate.js", flag="street")
        park.thing("StreetLock", [0.4, 0.4, 0.2], [2.6, 1.6, STREET_END + 0.45], "lock.js", tune="slls",
                   knows="street tune+street tune end",
                   flag="street")
        park.thing("Poster", [1, 1.4, 0.06], [-3.6, 1.6, STREET_END + 0.4], "clue.js", tune="sl", item="street tune",
                   text="@use.look", sound="poster", part="@part.first")
    park.pin(3, [3.6, 1.16, 3])
    park.litter("StreetLitter", [0, STREET_END], [0, GATE - 1], 2 * HALF_STREET, 1.0, seed=9)
    street_end(park, STREET_END)


def carousel_square(park):
    with park.wearing({"material": "snow.daimat"}):
        park.floor("Square", -26, 26, SQUARE_END - 6, STREET_END, SNOW)
    with park.wearing(park.HIDDEN):
        for side in (-1, 1):
            park.wall("Hedge%d" % side, [side * 25, SQUARE_END], [side * 25, STREET_END], 2.6)
            park.wall("Wing%d" % side, [side * 14, STREET_END], [side * 25, STREET_END], 2.6)
        carousel(park, 0, -54)
        park.block("Organ", [2.6, 2.6, 1], [-9.5, 1.3, -54], RED, rotation=[0, 90, 0])
        park.thing("OrganPipes", [0.2, 1, 1.6], [-8.9, 1.5, -54], "clue.js", tune="ls", item="organ tune", text="@use.listen",
                   part="@part.first", after="organ wind")
        for i, (x, z) in enumerate([(-18, -40), (17, -42), (19, -66), (-17, -68)]):
            park.block("Kiosk%d" % i, [3, 2.6, 3], [x, 1.3, z], RED)
        # the theatre, its door the only way on
        park.wall("Theatre", [-25, SQUARE_END], [25, SQUARE_END], 8, gaps=[(23.4, 3.2)], color=WALL, lintel=2.8)
        park.door("TheatreDoor", [3.2, 2.8, 0.15], [0, 1.4, SQUARE_END - 0.35], [3.3, 0, 0], RED, "gate.js", flag="theatre")
        park.thing("TheatreLock", [0.4, 0.4, 0.2], [2.4, 1.6, SQUARE_END + 0.3], "lock.js", tune="lssl", knows="organ tune+organ tune end",
                   flag="theatre")
    park.lamp("OrganLamp", [-8, 3, -54], 4, 8)
    park.television("TV4", [10.5, 1.47, -46], turn=-150)
    park.television("TV5", [-5, 1.67, SQUARE_END + 0.6], turn=10)
    park.pin(4, [18.2, 0.1, -68.2])
    with park.wearing(PAPER):
        park.room("Porch", -3, 3, SQUARE_END - 5, SQUARE_END - 0.4, 3, DARK, south=[(1.4, 3.2)])
    with park.wearing(CARPET):
        park.ornament("PorchCarpet", [5.7, 0.02, 4.3], [0, 0.012, SQUARE_END - 2.7])
    park.lamp("PorchLamp", [0, 2.5, SQUARE_END - 3.4], 1.6, 5)
    park.mark("TheatreDoorway", [0, 0.45, SQUARE_END - 3.2], "passage.js{to=theatre,spawn=Foyer,radius=1.5}")
    dress_square(park, SQUARE_END, STREET_END)
    dress_theatre(park, SQUARE_END + 0.16)


def carousel(park, x, z):
    """A ring of horses that turns, over a platform that does not have to."""
    park.block("Platform", [14, 0.1, 14], [x, 0.05, z], WOOD, kind="cylinder")
    park.block("Hub", [2.4, 4.6, 2.4], [x, 2.3, z], CREAM, kind="cylinder")
    park.mark("Carousel", [x, 0, z], "ride.js{speed=0.5,sound=gate,caption=@sound.carousel}")
    dress_carousel(park, x, z, HORSE_PLACES)
    # wide wet prints, far too large for a visitor
    with park.wearing({"renderer.enabled": 1}):
        for i, (px, pz) in enumerate([(6.2, 1), (5.9, 2.4), (5, 3.6), (3.9, 4.6)]):
            park.ornament("Print%d" % i, [0.34, 0.02, 0.5], [x + px, 0.11, z + pz], [0.02, 0.018, 0.018], kind="cylinder", rotation=[0, -20 * i, 0])

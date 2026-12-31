"""Places 5 and 6: the lake shore with its jetty, and the coaster that crosses the park."""
import coaster
from dress_lake import dress_jetty, dress_shore, dress_station, far_park
from greybox import CREAM, DARK, FLOOR, HIDE, RED, SNOW, TEAL, WALL, WOOD, Place
from surroundings import LAKE_SCENE, LAKE_SNOWFALL, add_lake, add_surroundings

SHORE, BANK = -14, 14           # z of the water's edge and of the wall behind the path
WEST, EAST = -6, 112
JETTY = 40                      # x


def build(out):
    lake = Place(out, "scenes/lake.daidalos")
    with lake.wearing({"material": "snow.daimat"}):
        lake.floor("Shore", WEST - 8, EAST + 8, SHORE, BANK + 6, SNOW)
    with lake.wearing(lake.HIDDEN):
        lake.wall("BankWall", [WEST, BANK], [EAST, BANK], 3, color=WALL)
        lake.wall("WestWall", [WEST, SHORE], [WEST, BANK], 3)
        lake.wall("EastWall", [EAST, SHORE], [EAST, BANK], 3)
        # nobody falls in: the jetty is the one gap
        lake.wall("Waterline", [WEST, SHORE + 0.3], [EAST, SHORE + 0.3], 1.1, gaps=[(JETTY - 1.7 - WEST, 3.4)])
    shore(lake)
    jetty(lake, JETTY)
    station(lake)
    errands(lake)
    for i, point in enumerate(coaster.TRACK):
        lake.mark("Track%d" % i, list(point))
    with lake.wearing({"material": "snow.daimat"}):
        lake.floor("RideEnd", 47, 57, 26, 40, SNOW)
    lake.parade([72.5, 11.2], 0, wakes="generator", speed=1.1, sight=12)
    for i, (x, z) in enumerate([(72.5, 4), (60, -4), (46, -10), (44, 2), (64, 6), (82, -8)]):
        lake.mark("Route%d" % i, [x, 0, z])
    lake.glimpse("Seen2", [JETTY, SHORE - 31.4], watched_from=[JETTY - 6, 0], radius=6, flees=20, stays=4)
    lake.inhabitants([0, 0], facing=-90, light="lake")
    ground = add_surroundings(lake, LAKE_SNOWFALL, LAKE_SCENE)
    add_lake(lake, LAKE_SCENE)
    lake.mark("CoasterLights", [0, 0, 0], "lamps.js{flag=coaster}")
    coaster.build(lake, ground, lights="CoasterLights")
    far_park(lake, LAKE_SCENE)
    return lake


def errands(lake):
    """What the generator and the track still lack."""
    lake.spot("SparkPlug", [30, 0.86, 11], "search.js", item="spark plug", text="@use.table")
    lake.spot("FuelCan", [88, 1.17, -7.4], "search.js", item="fuel can", text="@use.boat")
    lake.thing("Points", [0.2, 0.4, 0.2], [75.5, 1.2, 13.35], "lever.js", flag="points set", text="@use.points")
    lake.dress("Points", "park_kit/gate_lever")
    lake.mark("TrackRelay", [0, 0, 0], "relay.js{flags=points set,item=track set,found=@sound.points}")
    lake.note(8, [28.2, 0.82, 11.2])
    lake.scare("IceScare", [88, 1, -6], "+fuel can", radius=10, words="@scare.ice")


def shore(lake):
    lake.mark("FromTheatre", [-3, 0.45, 0], "checkpoint.js")
    with lake.wearing({"material": "paving.daimat"}):
        lake.block("Path", [100, 0.02, 3], [50, 0.01, 0], FLOOR)
    boats = [(12, -9, 20), (20, -10, -10), (54, -10, 5), (66, -9, 30), (88, -8, 0)]
    with lake.wearing(lake.HIDDEN):
        for i, (x, z, turn) in enumerate(boats):
            lake.block("Boat%d" % i, [1.7, 1.1, 4.2], [x, 0.55, z], [CREAM, RED, TEAL][i % 3], rotation=[0, 90 + turn, 0])
        lake.thing("Horn", [0.5, 0.4, 0.4], [16, 1.6, 3], "musicbox.js", radius=40, seconds=10, text="@use.horn",
                   caption="@sound.horn")
    sheds(lake)
    for i, x in enumerate((4, 26, 50, 74)):
        lake.bulbs("PathLights%d" % i, [x - 5, 3.6, 3.5], [x + 5, 3.6, 3.5], lamp=7)
    televisions = [(10, 6, -160), (46, 8, 180), (92, 6, -150)]
    for i, (x, z, turn) in enumerate(televisions):
        lake.television("TV%d" % i, [x, 1.47, z], turn=turn)
    lake.note(5, [29, 0.82, 11])
    lake.pin(8, [12, 0.1, -11.5])
    lake.pin(9, [88, 0.1, -11])
    dress_shore(lake, SHORE, len(boats), televisions, JETTY)


def sheds(lake):
    """Two boat sheds. In the first one there is a place to hide, the second one is shut."""
    with lake.wearing(lake.HIDDEN):
        lake.room("ShedA", 24, 34, 7, BANK - 0.4, 3, WOOD, north=[(3.5, 3)])
        lake.room("ShedB", 68, 77, 7, BANK - 0.4, 3, WOOD, north=[(3, 3)])
        lake.door("ShedDoor", [3, 2.6, 0.15], [72.5, 1.3, 6.7], [3.1, 0, 0], HIDE, "gate.js", flag="generator")
    with lake.wearing({"material": "timber.daimat"}):
        lake.block("ShedTable", [2, 0.8, 0.8], [29, 0.4, 11], WOOD)
    lake.hideout("ShedLocker", [32.8, 12.6], [1, 0])
    lake.hideout("NetHut", [58, 11.5], [0, 1])
    lake.hideout("KioskHut", [86, 11.5], [0, 1])


def jetty(lake, x):
    """Out to the generator; the only way back is the same."""
    with lake.wearing(lake.HIDDEN):
        lake.block("Jetty", [3.4, 1, 27], [x, -0.5, SHORE - 13.5], WOOD)
        for side in (-1, 1):
            lake.block("JettyRail%d" % side, [0.1, 1, 27], [x + side * 1.6, 0.5, SHORE - 13.5], DARK)
        lake.block("JettyHead", [9, 1, 9], [x, -0.5, SHORE - 31.4], WOOD)
        lake.room("PumpHouse", x - 4.2, x + 4.2, SHORE - 35.6, SHORE - 27.2, 3, WALL, south=[(3.2, 2)])
        lake.thing("Generator", [2.4, 1.3, 1.2], [x, 0.65, SHORE - 34.2], "crank.js", needs="spark plug+fuel can")
    lake.hideout("PumpLocker", [x + 3.2, SHORE - 30], [1, 0])
    lake.lamp("PumpLamp", [x, 2.7, SHORE - 31], 3, 8)
    lake.pin(10, [x - 3.4, 0.1, SHORE - 34.8])
    dress_jetty(lake, x, SHORE)


def station(lake):
    """The platform of the coaster at the east end of the path."""
    with lake.wearing(lake.HIDDEN):
        lake.block("Platform", [5, 0.12, 14], [97.6, 0.06, -2], FLOOR)
        for i, z in enumerate((-8.5, 4.5)):
            lake.block("RoofPost%d" % i, [0.3, 4.3, 0.3], [95.5, 2.15, z], DARK)
        lake.thing("Breaker", [0.25, 1.1, 0.8], [96, 1.3, 7], "breaker.js")
        lake.block("BreakerWall", [0.3, 2.4, 2], [95.7, 1.2, 7], WALL)
        car = coaster.TRACK[0]
        lake.block("CoasterCar", [1.3, 0.7, 2.6], [car[0], car[1] - 0.1, car[2]], TEAL, motion="kinematic", script="coaster.js")
    lake.bulbs("StationLights", [95, 3.4, -7], [95, 3.4, 4], lamp=8, flag="coaster")
    lake.lamp("StationLamp", [97, 3.4, 0], 3, 10)
    lake.mark("Checkpoint", [92, 0.45, 2], "checkpoint.js{radius=5}")
    lake.pin(11, [14.6, 0.1, 12.6])
    dress_station(lake)

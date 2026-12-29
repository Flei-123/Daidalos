"""Places 7 and 8: the service tunnel, the station and the broadcast room, all under roofs.
The tunnel runs north, bends east, and comes up into the station."""
from dress_lake import far_park
from dress_station import dress_hall, dress_studio, dress_tunnel
from dressing import BOARDS, CARPET, CONCRETE, PAPER, PLASTER
from greybox import CREAM, DARK, HIDE, KEY, RED, TEAL, WALL, WOOD, Place
from surroundings import add_surroundings

HALF = 1.6              # of the tunnel's width
HEIGHT = 2.8
BEND = -58              # z of the long wall where it turns east
HALL_WEST, HALL_EAST, HALL_NORTH, HALL_SOUTH = 34, 54, -66, -48
ABOVE_THE_PARK = 12     # metres from its ground to the floor of the station
VIEW = 39, 128          # x of the main street, and how far south of its middle the window is
UNDER_THE_STATION = -55, 30, 70, 222    # west, east, north, south in the numbers of the park: no tree grows through the floor
STUDIO = 42, 56, HALL_NORTH - 9.4, HALL_NORTH - 0.4        # west, east, north, south


def build(out):
    station = Place(out, "scenes/station.daidalos")
    with station.wearing(CONCRETE):
        tunnel(station)
    with station.wearing(PLASTER):
        hall(station)
    with station.wearing(PAPER):
        broadcast_room(station)
    valley(station, STUDIO[2])
    dress_tunnel(station, HALF, BEND, HALL_WEST)
    dress_hall(station, HALL_WEST, HALL_EAST, HALL_NORTH, HALL_SOUTH, BEND)
    dress_studio(station, *STUDIO)
    errands(station)
    station.parade([0, 6.4], 0, wakes="tunnel", speed=2.0, sight=11, hums="true", waits="studio")
    for i, (x, z) in enumerate([(0, -20), (0, -54), (20, -56), (40, -58)]):
        station.mark("Route%d" % i, [x, 0, z])
    station.inhabitants([0, 2], light="window")
    return station


def errands(station):
    """The second half of the service tune, and the key of the desk."""
    station.spot("ServiceTuneEnd", [-4.6, 1.4, -37.3], "clue.js", size=(0.4, 0.3, 0.1), tune="ll", item="service tune end",
                 text="@use.look", sound="sign", part="@part.second")
    station.spot("DeskKey", [16.4, 1.0, BEND + 2 * HALF + 0.9], "search.js", item="desk key", text="@use.barrel")
    station.note(9, [12.8, 0.82, BEND + 2 * HALF + 4.2])
    station.scare("NookScare", [15, 1, BEND + 2 * HALF + 2], "+desk key", radius=10, lamp="BendLamp", words="@scare.tunnel")


def tunnel(station):
    station.floor("TunnelFloor", -8, HALL_WEST, BEND - 1, 9)
    station.mark("TunnelMouth", [0, 0.45, 2], "checkpoint.js")
    station.wall("TunnelWest", [-HALF, BEND], [-HALF, 8], HEIGHT, gaps=[(22, 1.4)])
    station.wall("TunnelEast", [HALF, BEND + 2 * HALF], [HALF, 8], HEIGHT)
    station.wall("TunnelSouth", [-HALF, 8], [HALF, 8], HEIGHT)
    station.wall("TunnelNorth", [-HALF, BEND], [HALL_WEST, BEND], HEIGHT)
    station.wall("BendSouth", [HALF, BEND + 2 * HALF], [HALL_WEST, BEND + 2 * HALF], HEIGHT, gaps=[(12, 1.4)])
    station.block("TunnelRoof", [2 * HALF + 0.4, 0.2, 8 - BEND], [0, HEIGHT + 0.1, (8 + BEND) / 2], DARK)
    station.block("BendRoof", [HALL_WEST - HALF, 0.2, 2 * HALF + 0.4], [(HALL_WEST + HALF) / 2, HEIGHT + 0.1, BEND + HALF], DARK)
    for i, z in enumerate((-4, -26, -46)):
        station.lamp("TunnelLamp%d" % i, [0, 2.5, z], 2.5, 8, light_flicker=0.25)
    station.lamp("BendLamp", [18, 2.5, BEND + HALF], 2.5, 8, light_flicker=0.25)
    station.mark("Halfway", [0, 0.45, -13], "trigger.js{flag=tunnel,radius=2.4}")
    # a wheel to hold; behind it the first side room
    station.wall("Bulkhead", [-HALF, -22], [HALF, -22], HEIGHT, gaps=[(0.9, 1.4)], color=TEAL)
    with station.wearing(station.HIDDEN):
        station.door("BulkheadDoor", [1.4, 2.2, 0.15], [0, 1.1, -21.75], [0, 2.3, 0], TEAL, hold=0.8)
    station.room("PipeRoom", -7, -HALF, -38.4, -32.6, HEIGHT, east=[(2.4, 1.4)])
    station.hideout("PipeLocker", [-6.2, -33.6], [-1, 0])
    station.pin(12, [-6.4, 0.1, -37.8])
    with station.wearing(station.HIDDEN):
        station.block("Crates", [1.1, 1.1, 1.1], [-0.9, 0.55, -44], WOOD)
    station.television("TV0", [1.2, 1.8, -31], turn=-90)
    # the gate that wants a tune; the sign with it hangs right there
    station.wall("TuneWall", [8, BEND], [8, BEND + 2 * HALF], HEIGHT, gaps=[(0.8, 1.6)], color=TEAL)
    with station.wearing(station.HIDDEN):
        station.door("TuneGate", [0.15, 2.2, 1.6], [7.75, 1.1, BEND + 1.6], [0, 2.3, 0], DARK, "gate.js", flag="service gate", seconds=0.8)
        station.thing("ServiceSign", [0.7, 0.5, 0.06], [4.5, 1.6, BEND + 0.2], "clue.js", tune="ss", item="service tune", sound="sign",
                      part="@part.first")
        station.thing("ServiceLock", [0.2, 0.4, 0.4], [7.75, 2.45, BEND + 1.6], "lock.js", tune="ssll", knows="service tune+service tune end",
                      flag="service gate", range=7)
    station.room("StaffNook", 11, 18, BEND + 2 * HALF, BEND + 2 * HALF + 5, HEIGHT, north=[(2.4, 1.8)])
    station.hideout("StaffLocker", [17.2, BEND + 2 * HALF + 3.8], [1, 0])
    station.note(6, [12, 0.82, BEND + 2 * HALF + 4.2])
    with station.wearing(station.HIDDEN):
        station.block("StaffTable", [1.6, 0.8, 0.8], [12.2, 0.4, BEND + 2 * HALF + 4.2], WOOD)


def hall(station):
    """The station: benches, a clock, the staff room with the last key."""
    with station.wearing(BOARDS):
        station.floor("HallFloor", HALL_WEST, HALL_EAST + 1, HALL_NORTH - 0.2, HALL_SOUTH + 1, CREAM)
        station.floor("StaffFloor", HALL_EAST + 1, HALL_EAST + 6, -57, -50, CREAM)
    station.room("Hall", HALL_WEST, HALL_EAST, HALL_NORTH, HALL_SOUTH, 5, CREAM, ceiling=(WOOD, BOARDS),
                 west=[(8, 3.2)], north=[(14, 1.6)], east=[(12, 1.4)])
    station.mark("HallEntry", [HALL_WEST + 1.5, 0.45, BEND + HALF], "trigger.js{flag=station,radius=3}")
    station.mark("HallCheckpoint", [HALL_WEST + 3, 0.45, BEND + HALF], "checkpoint.js")
    for i, z in enumerate((-62, -53)):
        with station.wearing(station.HIDDEN):
            station.block("HallBench%d" % i, [5, 0.9, 0.8], [43, 0.45, z], WOOD)
    with station.wearing(station.HIDDEN):
        station.block("Clock", [1.2, 1.2, 0.2], [44, 3.6, HALL_NORTH + 0.3], TEAL)
    station.hideout("HallLocker", [HALL_WEST + 1.2, HALL_SOUTH - 1.2], [0, 1])
    station.hideout("PosterBox", [HALL_EAST - 1.2, HALL_NORTH + 1.2], [1, 0])
    station.lamp("HallLamp", [44, 4.4, -57], 16, 18)
    station.television("TV1", [36, 1.9, HALL_NORTH + 0.6], turn=20)
    station.room("StaffRoom", HALL_EAST + 0.3, HALL_EAST + 5, -56.4, -50.6, 2.8, west=[(1.9, 2)])
    with station.wearing(station.HIDDEN):
        station.block("StaffDesk", [0.8, 0.8, 2], [HALL_EAST + 4.2, 0.4, -53.4], WOOD)
    station.thing("StudioKey", [0.12, 0.06, 0.25], [HALL_EAST + 4, 0.84, -53.4], "key.js", KEY, item="studio key", needs="desk key",
                  locked="@locked.desk")
    station.lamp("StaffLamp", [HALL_EAST + 3, 2.5, -53.4], 3, 6)


def broadcast_room(station):
    """A wall of screens, a microphone, a window to the road."""
    west, east, north, south = STUDIO
    with station.wearing(CARPET):
        station.floor("StudioFloor", west - 1, east + 1, north - 1, south + 0.2, RED)
    with station.wearing(station.HIDDEN):
        station.door("StudioDoor", [1.6, 2.2, 0.12], [48.8, 1.1, HALL_NORTH + 0.3], [1.7, 0, 0], RED, needs="studio key")
    station.wall("StudioWest", [west, north], [west, south], 3.4)
    station.wall("StudioEast", [east, north], [east, south], 3.4)
    station.wall("StudioSouth", [west, south], [east, south], 3.4, gaps=[(5.9, 1.8)])
    station.wall("StudioSill", [west, north], [east, north], 1)
    station.wall("StudioLintel", [west, north], [east, north], 0.6, base=2.8)
    with station.wearing(BOARDS):
        station.block("StudioRoof", [east - west, 0.2, south - north], [(west + east) / 2, 3.5, (north + south) / 2], WOOD)
    with station.wearing(station.HIDDEN):
        station.block("Console", [4, 0.9, 1], [49, 0.45, north + 1.8], WOOD)
        station.thing("Microphone", [0.14, 0.4, 0.14], [49, 1.1, north + 1.8], "microphone.js")
    for i in range(6):
        station.television("TV%d" % (i + 2), [west + 0.7, 0.9 + 0.75 * (i // 3), north + 3 + (i % 3) * 1.1], turn=90)
    station.lamp("StudioLamp", [49, 3, north + 4.5], 8, 11)
    station.mark("Ending", [49, 1, north + 2], "ending.js")
    station.mark("InStudio", [49, 0.45, south - 2.6], "trigger.js{flag=studio,radius=1.8}")
    station.mark("Threshold", [48.8, 0.45, HALL_NORTH + 1.3])


def valley(station, north):
    """The park below the window, and who comes to its gate."""
    west, south = VIEW[0], north - VIEW[1]
    with station.lowered(ABOVE_THE_PARK):
        add_surroundings(station, {}, (west, south), clear=UNDER_THE_STATION)
        far_park(station, (west, south))
        for i in range(8):
            name = "Headlights%d" % i
            station.mark(name, [west + (2.6 if i % 2 else -2.6), 0.6, south + 37 + i * 5])
            for side in (-1, 1):
                station.ornament("%s_%d" % (name, side), [0.5, 0.5, 0.3], [side * 0.75, 0, 0], DARK, kind="sphere", parent=name)

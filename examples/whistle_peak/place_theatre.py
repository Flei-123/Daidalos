"""Place 4: the theatre and its costume workshop, indoors. The foyer is in the south, the
workshop in the north; two ways, west and east of the stage, lead from one to the other."""
from dress_theatre import dress_backstage, dress_foyer, dress_hall
from dressing import BOARDS, CARPET, PAPER, PLASTER
from greybox import CREAM, DARK, HIDE, KEY, RED, TEAL, WALL, WOOD, Place

WEST, EAST = -15, 15
FOYER, HALL, STAGE, CORRIDOR, REAR = 10, 0, -18, -26, -29.5      # z of the south side of each
BACK = -37
ROWS = 6


def build(out):
    theatre = Place(out, "scenes/theatre.daidalos")
    with theatre.wearing(BOARDS):
        theatre.floor("Floor", WEST - 1, EAST + 1, BACK - 1, FOYER + 1)
    with theatre.wearing(PLASTER):
        theatre.block("Ceiling", [EAST - WEST + 2, 0.3, FOYER - BACK + 2], [0, 6.2, (FOYER + BACK) / 2], DARK)
        backstage(theatre)
    with theatre.wearing(PAPER):
        shell(theatre)
        foyer(theatre)
        auditorium(theatre)
    dress_foyer(theatre, WEST, EAST, FOYER)
    dress_hall(theatre, WEST, EAST, STAGE, ROWS)
    dress_backstage(theatre, CORRIDOR, REAR, BACK)
    errands(theatre)
    theatre.parade([-12.5, -34.5], 180, wakes="+fuse", speed=1.0, sight=9)
    for i, (x, z) in enumerate([(-12.5, -31), (-13.5, -27.6), (-13.5, -10), (-13.4, -1.6), (0, -1.6), (13.4, -1.6),
                                (13.5, -10), (13.5, -27.6), (0, -27.6)]):
        theatre.mark("Route%d" % i, [x, 0, z])
    theatre.inhabitants([0, 8], light="indoors")
    hall_reverb(theatre)
    return theatre


def errands(theatre):
    """The drawer's key before the workshop's, two counterweights before the way out."""
    theatre.spot("DrawerKey", [12.2, 1.0, 8.4], "search.js", item="drawer key", text="@use.figures")
    for name, side, flag in (("WeightWest", -1, "weight west"), ("WeightEast", 1, "weight east")):
        theatre.thing(name, [0.2, 0.4, 0.2], [side * 10.85, 1.2, -22], "lever.js", flag=flag, text="@use.weight")
        theatre.dress(name, "park_kit/gate_lever")
    theatre.mark("ExitRelay", [0, 0, 0], "relay.js{flags=weight west+weight east,item=exit released,found=@sound.weights}")
    theatre.note(7, [-7, 1.12, 5])
    theatre.scare("FoyerScare", [8, 1, 7], "+drawer key", radius=12, lamp="FoyerLamp", words="@scare.doors")


def hall_reverb(theatre):
    """One big room of plaster and boards answers every step."""
    theatre.add("HallReverb", kind="empty", position=[0, 3, (FOYER + BACK) / 2],
                props={"reverb.enabled": 1, "reverb.size": [EAST - WEST, 6, FOYER - BACK],
                       "reverb.decay": 1.6, "reverb.level": 0.25, "reverb.fade": 3})


def shell(theatre):
    theatre.wall("OuterWest", [WEST, BACK], [WEST, FOYER], 6)
    theatre.wall("OuterEast", [EAST, BACK], [EAST, FOYER], 6, gaps=[(41, 1.6)])
    theatre.wall("OuterSouth", [WEST, FOYER], [EAST, FOYER], 6)
    theatre.wall("OuterNorth", [WEST, BACK], [EAST, BACK], 6)


def foyer(theatre):
    theatre.mark("Foyer", [0, 0.45, 8], "checkpoint.js")
    theatre.wall("FoyerWall", [WEST, HALL], [EAST, HALL], 6, gaps=[(1, 2), (13.5, 3), (27, 2)], color=RED)
    with theatre.wearing(theatre.HIDDEN):
        theatre.block("TicketDesk", [4, 1.1, 1], [-6, 0.55, 5], WOOD)
    theatre.hideout("FoyerCupboard", [-10, 9.2], [0, 1])
    theatre.lamp("FoyerLamp", [0, 3.9, 5], 14, 17)
    theatre.television("TV0", [6, 1.6, 9.4], turn=180)
    with theatre.wearing(theatre.HIDDEN):
        theatre.block("ScreenShelf0", [1.2, 1.2, 0.8], [6, 0.65, 9.3], WOOD)
    theatre.note(3, [-5, 1.12, 5])
    theatre.pin(5, [-6, 0.1, 5.9])
    # the fire exit leads down to the lake
    with theatre.wearing(theatre.HIDDEN):
        theatre.door("FireExit", [0.12, 2.3, 1.6], [EAST - 0.25, 1.15, 4.8], [0, 0, 1.7], TEAL, needs="fuse+exit released", locked="@locked.exit",
                     hold=0.6)
    theatre.floor("ExitFloor", EAST + 1, EAST + 5, 2, 8)
    theatre.room("ExitWay", EAST + 0.3, EAST + 4, 3.2, 6.6, 2.6, DARK, west=[(0.6, 1.8)])
    theatre.mark("FireExitDoorway", [EAST + 2.6, 0.45, 4.8], "passage.js{to=lake,spawn=FromTheatre}")


def auditorium(theatre):
    """Seats a ducked visitor is not seen behind."""
    for row in range(ROWS):
        z = -3.6 - row * 1.8
        for side in (-1, 1):
            with theatre.wearing(theatre.HIDDEN):
                theatre.block("Seats%d_%d" % (row, side), [8.6, 1.05, 0.5], [side * 6.2, 0.52, z], RED)
    with theatre.wearing(BOARDS):
        theatre.block("Stage", [21, 1.1, STAGE - CORRIDOR - 0.6], [0, 0.55, (STAGE + CORRIDOR) / 2], WOOD)
    for side in (-1, 1):
        theatre.wall("Proscenium%d" % side, [side * 10.6, CORRIDOR + 0.3], [side * 10.6, STAGE + 1], 6, color=DARK)
        with theatre.wearing(theatre.HIDDEN):
            theatre.block("Curtain%d" % side, [4, 5, 0.3], [side * 8.4, 3.6, STAGE - 0.8], RED)
        theatre.hideout("CurtainBox%d" % side, [side * 9.6, -16], [side * -1, 0])
    with theatre.wearing(CARPET):
        theatre.block("Backdrop", [21, 5, 0.2], [0, 3.5, CORRIDOR + 0.2], TEAL)
    with theatre.wearing(theatre.HIDDEN):
        theatre.thing("MusicBox", [0.6, 0.5, 0.4], [0, 1.0, -16.2], "musicbox.js")
    with theatre.wearing(BOARDS):
        theatre.block("MusicBoxStand", [0.8, 0.75, 0.6], [0, 0.375, -16.2], WOOD)
    theatre.lamp("StageLamp", [0, 5, -15], 14, 18)
    theatre.lamp("HallLamp", [-6.2, 4.0, -7.5], 5, 14)
    # a last footlight: the set behind it can be read from the seats
    theatre.lamp("Footlight", [-3.4, 1.6, STAGE - 1.2], 5, 9, light_flicker=0.15)
    theatre.television("TV1", [5, 1.55, STAGE - 1], turn=0)
    theatre.pin(6, [-9.4, 1.2, STAGE - 2])


def backstage(theatre):
    """A corridor behind the stage, three rooms along it."""
    theatre.wall("CorridorWall", [-10.6, CORRIDOR], [10.6, CORRIDOR], 3.2)
    theatre.wall("RoomsWall", [WEST, REAR], [EAST, REAR], 3.2, gaps=[(1, 3), (14.2, 1.6), (25, 1.4)])
    for x in (-6, 6):
        theatre.wall("Between%+d" % x, [x, BACK], [x, REAR], 3.2)
    theatre.hideout("Wardrobe1", [-4, -27], [0, 1])
    theatre.hideout("Wardrobe2", [7, -27], [0, 1])
    theatre.lamp("CorridorLamp", [2, 2.9, -28], 3, 9)
    # dressing room, east: the key
    with theatre.wearing(theatre.HIDDEN):
        theatre.block("DressingTable", [2.6, 0.8, 0.7], [11, 0.4, BACK + 0.8], WOOD)
    theatre.thing("WorkshopKey", [0.25, 0.06, 0.12], [11, 0.84, BACK + 0.9], "key.js", KEY, item="workshop key",
                  needs="drawer key", locked="@locked.drawer")
    theatre.lamp("DressingLamp", [11, 2.6, -34], 4, 7)
    theatre.note(4, [12, 0.82, BACK + 0.8])
    theatre.pin(7, [13.8, 0.1, -30.5])
    # costume workshop, in the middle: an empty stand, the fuse
    with theatre.wearing(theatre.HIDDEN):
        theatre.door("WorkshopDoor", [1.6, 2.2, 0.12], [0, 1.1, REAR + 0.25], [1.7, 0, 0], RED, needs="workshop key")
        theatre.block("Workbench", [3, 0.9, 0.9], [-3, 0.45, BACK + 0.9], WOOD)
    theatre.thing("Fuse", [0.12, 0.12, 0.3], [-2.6, 0.97, BACK + 1.1], "key.js", KEY, item="fuse", text="@take.fuse")
    with theatre.wearing(theatre.HIDDEN):
        theatre.block("StandFoot", [1.2, 0.2, 1.2], [3.2, 0.1, -34.6], DARK)
        theatre.block("StandPole", [0.1, 2.3, 0.1], [3.2, 1.25, -34.6], DARK)
        theatre.block("StandArms", [1.1, 0.08, 0.08], [3.2, 1.7, -34.6], DARK)
    theatre.lamp("WorkshopLamp", [0, 2.7, -34], 4, 8)
    theatre.mark("Workshop", [0, 0.45, -32], "checkpoint.js{radius=1.8}")
    # the store in the west opens by itself
    with theatre.wearing(theatre.HIDDEN):
        theatre.block("StoreShelves", [0.6, 2.4, 5], [WEST + 0.6, 1.2, -34], CREAM)
    with theatre.wearing(BOARDS):
        theatre.door("StoreDoor", [3, 3, 0.15], [-12.5, 1.5, REAR + 0.25], [0, 0, 0], HIDE, "store.js")

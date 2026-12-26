"""The theatre from the inside: foyer, hall with its stage, and the workshop behind it."""
from dressing import CARPET, INSIDE, KIT, panelling


def dress_foyer(theatre, west, east, south):
    panelling(theatre, "South", [east, south - INSIDE], [west, south - INSIDE], 180)
    panelling(theatre, "North", [west, INSIDE], [east, INSIDE], 0, gaps=[(1, 3), (13.5, 16.5), (27, 29)])
    panelling(theatre, "West", [west + INSIDE, south], [west + INSIDE, 0], 90)
    panelling(theatre, "East", [east - INSIDE, 0], [east - INSIDE, south], -90, gaps=[(4, 5.6)])
    theatre.dress("TicketDesk", KIT + "ticket_desk", down=0.55)
    theatre.model("TV0Stand", KIT + "tv_stand_dry", [6, 0, 9.3], turn=180)
    theatre.model("FoyerChandelier", KIT + "chandelier", [0, 4.4, 5])
    theatre.dress("FireExit", KIT + "office_door", down=1.15, turn=-90, scale=1.05)
    with theatre.wearing(CARPET):
        theatre.ornament("FoyerCarpet", [3.0, 0.02, south - 0.3], [0, 0.01, south / 2])
        theatre.ornament("CrossCarpet", [27, 0.02, 1.8], [0, 0.007, 2.2])
    for i, (x, z, turn) in enumerate(((-2.6, 3.4, 90), (2.6, 3.4, 90), (2.6, 6.2, 90), (-9.6, 5.6, 65))):
        theatre.model("Rope%d" % i, KIT + "rope_stand", [x, 0, z], turn)
    for i, (recipe, x) in enumerate((("poster_dance", -9.5), ("poster_winter", -6.5), ("poster_coaster", 6.5), ("poster_dance", 9.5))):
        theatre.model("FoyerPoster%d" % i, KIT + recipe, [x, 1.5, INSIDE + 0.03], scale=1.7, tilt=-4 if i == 2 else 0)
    theatre.model("FoyerMannequins", KIT + "mannequins", [12.6, 0, 8.6], turn=215)
    theatre.model("FoyerSign", KIT + "sign_cloakroom", [-6, 3.3, INSIDE + 0.02], scale=0.9)
    theatre.model("ExitBoxes", KIT + "breaker_box", [east + 3.8, 1.1, 5.9], turn=0)


def dress_hall(theatre, west, east, front, rows):
    """`front`: z of the edge of the stage. `rows`: how many rows of seats, on both sides of the aisle."""
    for row in range(rows):
        for side in (-1, 1):
            theatre.dress("Seats%d_%d" % (row, side), KIT + "theatre_seats", down=0.52, turn=180)
    for side, x, turn in ((-1, west + INSIDE, 90), (1, east - INSIDE, -90)):
        panelling(theatre, "Hall%d" % side, [x, -INSIDE], [x, front], turn)
    panelling(theatre, "HallBack", [east, -INSIDE], [west, -INSIDE], 180, gaps=[(1, 3), (13.5, 16.5), (27, 29)])
    with theatre.wearing(CARPET):
        theatre.ornament("Aisle", [2.6, 0.02, 15.5], [0, 0.01, -8.0])
        for side in (-1, 1):
            theatre.ornament("SideAisle%d" % side, [2.2, 0.02, 17.6], [side * 12.9, 0.01, -9.0])
    # it came down one winter
    theatre.model("FallenChandelier", KIT + "chandelier_dead", [6.6, 1.15, -8.2], tilt=24)
    theatre.model("HallChandelier", KIT + "chandelier_dead", [-6.2, 4.6, -8.2])
    dress_stage(theatre, front)
    for side in (-1, 1):
        for i, z in enumerate((-4.5, -9.5, -14.5)):
            theatre.model("HallPoster%d_%d" % (side, i), KIT + ("poster_dance", "poster_winter", "poster_coaster")[(i + side) % 3],
                          [side * (15 - INSIDE - 0.03), 1.55, z], turn=-90 * side, scale=1.6, tilt=3 if i == 1 else 0)


def dress_stage(theatre, front):
    theatre.model("StageFront", KIT + "stage_front", [0, 0, front - 0.28])
    theatre.model("ProsceniumArch", KIT + "proscenium", [0, 0, front + 0.15], scale=0.97)
    theatre.model("StageSet", KIT + "stage_set", [0, 1.1, front - 6.4], scale=0.96)
    for side in (-1, 1):
        theatre.model("CurtainFolds%d" % side, KIT + "stage_curtain", [side * 8.0, 1.12, front - 0.8], turn=180 * (side > 0), scale=0.95)
    theatre.dress("MusicBox", KIT + "music_box", down=0.25)
    for i, (x, z, turn) in enumerate(((-3.6, -21.6, 25), (4.4, -22.8, -30))):
        theatre.model("StageMannequin%d" % i, KIT + "mannequins", [x, 1.1, z], turn)


def dress_backstage(theatre, corridor, rear, back):
    """`corridor`, `rear`, `back`: z of the wall behind the stage, of the front and of the back wall of the rooms."""
    for i, (x, z, turn) in enumerate(((-8.6, corridor - 0.5, 0), (2.4, corridor - 0.5, 180), (9.4, corridor - 0.5, 0), (-3.4, rear + 0.5, 0),
                                      (7.4, rear + 0.5, 180), (8.2, rear - 0.6, 0))):
        theatre.model("CostumeRack%d" % i, KIT + "costume_rack", [x, 0, z], turn)
    theatre.dress("DressingTable", KIT + "dressing_table", down=0.4)
    theatre.model("DressingShelf", KIT + "mask_shelf", [6.45, 0, -33.4], turn=90, scale=0.95)
    theatre.model("DressingMannequins", KIT + "mannequins", [13.6, 0, -35.6], turn=-60)
    theatre.dress("Workbench", KIT + "sewing_table", down=0.45)
    theatre.dress("WorkshopDoor", KIT + "office_door", down=1.1, scale=1.05)
    theatre.model("WorkshopShelf", KIT + "mask_shelf", [-5.55, 0, -32.6], turn=90)
    theatre.model("WorkshopMannequins", KIT + "mannequins", [0.9, 0, -36.1], turn=20)
    theatre.model("WorkshopRack", KIT + "costume_rack", [5.4, 0, -31.6], turn=90)
    theatre.model("StandOfTheFigure", KIT + "tall_stand", [3.2, 0, -34.6], turn=-12)
    for i, z in enumerate((-32.9, -35.2)):
        theatre.model("StoreShelf%d" % i, KIT + "mask_shelf", [-14.45, 0, z], turn=90, scale=0.95)
    with theatre.wearing(CARPET):
        theatre.ornament("WorkshopRug", [3.4, 0.02, 2.4], [-1.6, 0.01, -34.2])

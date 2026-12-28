"""One leg of an oil rig and more: four legs, braces, a deck with rails, a cabin and lamps.
Metres; the sea is at y = 0, the deck stands above the highest waves of a hurricane."""

LEGS = [(x, z) for x in (-13, 13) for z in (-10, 10)]
LEG_WIDTH = 2.6
SEABED = -30
DECK = 12.0                     # its upper side
DECK_SIZE = (34, 1.0, 27)
LANDING = 3.2                   # the catwalk that waves reach
RAIL = 1.1

GLASS = {"warm": [1.0, 0.56, 0.2], "cold": [0.78, 0.9, 1.0], "red": [1.0, 0.06, 0.03]}


def add_legs(sea, steel):
    top = DECK - DECK_SIZE[1]
    for i, (x, z) in enumerate(LEGS):
        sea.add("Leg%d" % i, kind="cylinder", size=[LEG_WIDTH, top - SEABED, LEG_WIDTH], position=[x, (top + SEABED) / 2, z],
                props={"material": steel["yellow"]})
        sea.add("Collar%d" % i, kind="cylinder", size=[LEG_WIDTH + 0.7, 0.8, LEG_WIDTH + 0.7], position=[x, top - 0.6, z],
                props={"material": steel["dark"]})


def add_braces(sea, steel):
    for level, y in enumerate((6.6, -3.5)):
        for side in (-1, 1):
            sea.add("BraceX%d%d" % (level, side), kind="cylinder", size=[0.8, 26, 0.8], position=[0, y, side * 10],
                    rotation=[0, 0, 90], props={"material": steel["yellow"]})
            sea.add("BraceZ%d%d" % (level, side), kind="cylinder", size=[0.8, 20, 0.8], position=[side * 13, y, 0],
                    rotation=[90, 0, 0], props={"material": steel["yellow"]})


def add_rails(sea, name, middle, size, steel, sides):
    """Posts and two bars around a platform whose upper side is at middle[1]."""
    x, y, z = middle
    for side in sides:
        along_x = side in "ns"
        length, off = (size[0], size[1] / 2) if along_x else (size[1], size[0] / 2)
        off *= -1 if side in "nw" else 1
        at = (lambda t: [x + t, z + off]) if along_x else (lambda t: [x + off, z + t])
        for high in (RAIL, RAIL * 0.55):
            px, pz = at(0)
            sea.add("%s_%s_bar%d" % (name, side, high * 100), size=[length, 0.06, 0.06] if along_x else [0.06, 0.06, length],
                    position=[px, y + high, pz], props={"material": steel["paint"]})
        posts = max(2, round(length / 2.4))
        for i in range(posts + 1):
            px, pz = at(length * (i / posts - 0.5))
            sea.add("%s_%s_post%d" % (name, side, i), size=[0.07, RAIL, 0.07], position=[px, y + RAIL / 2, pz],
                    props={"material": steel["paint"]})


def add_decks(sea, steel):
    sea.add("Deck", size=DECK_SIZE, position=[0, DECK - DECK_SIZE[1] / 2, 0], props={"material": steel["plate"]})
    add_rails(sea, "Rail", [0, DECK, 0], [DECK_SIZE[0] - 0.3, DECK_SIZE[2] - 0.3], steel, "nsew")
    sea.add("Landing", size=[20, 0.3, 3], position=[0, LANDING - 0.15, 12.4], props={"material": steel["plate"]})
    add_rails(sea, "LandingRail", [0, LANDING, 12.4], [19.8, 2.8], steel, "s")
    for x in (-8, 8):
        sea.add("Hanger%d" % x, size=[0.25, DECK - LANDING - 1, 0.25], position=[x, (DECK + LANDING) / 2 - 0.5, 11.2],
                props={"material": steel["dark"]})
    sea.add("Cabin", size=[9, 4.2, 7], position=[-9, DECK + 2.1, -6], props={"material": steel["white"]})
    sea.add("CabinRoof", size=[9.8, 0.25, 7.8], position=[-9, DECK + 4.3, -6], props={"material": steel["dark"]})
    sea.add("Tank", kind="cylinder", size=[3.4, 5, 3.4], position=[5, DECK + 2.5, -8], props={"material": steel["white"]})
    sea.add("Mast", size=[0.5, 15, 0.5], position=[10, DECK + 7.5, -6], props={"material": steel["dark"]})
    for i, x in enumerate((1.5, 3.2, 8.5)):
        sea.add("Crate%d" % i, size=[1.4, 1.3, 1.2], position=[x, DECK + 0.65, 3 - i], rotation=[0, 17 * i, 0],
                props={"material": steel["dark"]})


def add_lamp(sea, name, position, kind, brightness, reach):
    """A lamp in its glass; the light starts a little below."""
    sea.add(name, kind="light", light="point", position=[position[0], position[1] - 0.3, position[2]],
            intensity=brightness, props={"light.color": GLASS[kind], "light.range": reach})
    sea.add(name + "Glass", kind="sphere", size=[0.32, 0.32, 0.32], position=position,
            props={"material": "materials/lit_%s.daimat" % kind})


def add_lamps(sea):
    add_lamp(sea, "LampCabin", [-4.1, DECK + 3.6, -3.5], "warm", 40, 30)
    add_lamp(sea, "LampMast", [10, DECK + 8, -5.4], "cold", 130, 60)
    add_lamp(sea, "Beacon", [10, DECK + 15.3, -6], "red", 25, 40)
    for i, x in enumerate((-8, 8)):
        add_lamp(sea, "LampLanding%d" % i, [x, LANDING + 4.6, 12.0], "warm", 55, 34)
    for i, z in enumerate((-13.8, 13.8)):
        sea.add("Flood%d" % i, kind="light", light="spot", position=[0, DECK - 0.6, z], look_at=[0, 0, z * 2.6],
                intensity=330, props={"light.color": GLASS["cold"], "light.range": 110, "light.cone": 70})


def add_rig(sea, steel):
    add_legs(sea, steel)
    add_braces(sea, steel)
    add_decks(sea, steel)
    add_lamps(sea)

"""The houses of the street corner. A front is a wall with openings; whatever
stands in the openings and on the wall is a recipe of examples/models/street."""
import math

from assets import model
from stage import MANY

KERB, FRONT, HOUSE_END = 0.14, -2.6, 4.2
FLOOR_HEIGHT = 3.0
WINDOW = [1.05, 1.5]
WINDOW_MIDDLE = KERB + 1.75             # above the floor of its storey
SHOP_DOOR = 2.9
SHOP_LAMP = [1.0, 0.82, 0.6]


class Front:
    """The front of a house, seen from outside: `along` runs to the right from
    its left edge, `out` towards the street. `turn` 0 looks along +z."""

    def __init__(self, s, engine, left, turn, width, height, wall):
        self.s, self.engine, self.left, self.turn = s, engine, left, turn
        self.width, self.height, self.wall = width, height, wall
        self.openings = []

    def at(self, along, y, out=0.0):
        angle = math.radians(self.turn)
        return [self.left[0] + along * math.cos(angle) + out * math.sin(angle), y,
                self.left[1] - along * math.sin(angle) + out * math.cos(angle)]

    def put(self, name, recipe, along, y, scale=1.0):
        self.s.model(name, model(self.engine, "street/" + recipe), self.at(along, y), self.turn, scale, props=MANY)

    def box(self, name, size, along, y, out, material, **args):
        self.s.box(name, size, self.at(along, y, out), material, turn=self.turn, **args)

    def opening(self, along, y, size):
        self.openings.append(([size[0], size[1], 1], [along - self.width / 2, y - self.height / 2, 0]))

    def window(self, along, y, room):
        """`room` is what shows behind the curtains, dark or lit."""
        self.opening(along, y, WINDOW)
        self.put("Window", "window", along, y)
        self.box("WindowRoom", [1.5, 1.9, 0.02], along, y, -0.92, room, props=MANY)

    def cornice(self, y, scale=1.0):
        module = 2.2 * scale
        count = round(self.width / module)
        for i in range(count):
            self.put("Cornice", "cornice", (i + 0.5) * self.width / count, y, scale)

    def quoins(self, along):
        """A corner of dressed stone; its blocks run to the left and back."""
        for storey in range(3):
            self.put("Quoins", "quoins", along, 0.3 + storey * 3)

    def build(self, name):
        self.s.wall_with_openings(name, [self.width, self.height, 0.3], self.at(self.width / 2, self.height / 2, -0.15),
                                  self.wall, self.openings, turn=self.turn)


def rows_of_windows(front, m, alongs, storeys, lit):
    for column, along in enumerate(alongs):
        for storey in storeys:
            room = m["room_lit" if lit(column, storey) else "room_dark"]
            front.window(along, storey * FLOOR_HEIGHT + WINDOW_MIDDLE, room)


def corner_house(s, engine, m, night):
    wide, high, deep = 13.2, FLOOR_HEIGHT * 3 + 0.9, 9.0
    street = Front(s, engine, [HOUSE_END - wide, FRONT], 0, wide, high, m["front"])
    lit = (lambda column, storey: (column * 2 + storey) % 3 == 0) if night else (lambda *_: False)
    rows_of_windows(street, m, [1.8, 4.2, 6.6, 9.0, 11.4], (1, 2), lit)
    street.window(4.2, WINDOW_MIDDLE, m["room_dark"])
    street.opening(9.0, KERB + 1.45, [3.6, 2.3])
    street.opening(9.0 + SHOP_DOOR, KERB + 1.15, [1.1, 2.3])
    street.build("House")

    side = Front(s, engine, [HOUSE_END, FRONT], 90, deep, high, m["front"])
    rows_of_windows(side, m, [2.2, 4.6, 7.0], (0, 1, 2), lambda column, storey: night and (column + storey) % 4 == 1)
    side.build("HouseSide")
    for front in (street, side):
        front.cornice(high)
        front.cornice(FLOOR_HEIGHT + 0.64, scale=0.5)
    street.quoins(wide)
    for along, size in ((2.2, 4.4), (6.15, 1.6), (12.6, 0.24)):
        street.box("Base", [size, 0.5, 0.1], along, KERB + 0.2, 0.01, m["base"], bevel=0.015)
    side.box("Base", [deep - 0.5, 0.5, 0.1], deep / 2 + 0.25, KERB + 0.2, 0.01, m["base"], bevel=0.015)
    street.put("Downpipe", "downpipe", 0.12, 0.0)
    street.put("Downpipe", "downpipe", wide - 0.6, 0.0)
    s.box("HouseRoof", [wide, 0.2, deep], [HOUSE_END - wide / 2, high + 0.1, FRONT - deep / 2], m["base"])


def next_house(s, engine, m, night):
    """Brick, joins the corner house on its left."""
    wide, high = 12.0, 11.4
    front = Front(s, engine, [HOUSE_END - 13.2 - wide, FRONT - 0.2], 0, wide, high, m["brick"])
    rows_of_windows(front, m, [3.0, 5.4, 7.8, 10.2], (0, 1, 2), lambda column, storey: night and (column + storey) % 3 == 1)
    front.build("NextHouse")
    front.cornice(high)
    front.cornice(FLOOR_HEIGHT + 0.64, scale=0.5)
    front.box("Base", [wide, 0.6, 0.12], wide / 2, KERB + 0.2, 0.01, m["base"], bevel=0.015)
    s.box("NextHouseRoof", [wide, 0.2, 9], [front.left[0] + wide / 2, high + 0.1, FRONT - 4.7], m["base"])


def house_across(s, engine, m, night):
    """Over the side street: no camera looks at it, windows and paint reflect it."""
    wide, high = 9.0, 8.2
    lit = lambda column, storey: night and (column + storey) % 3 == 0       # noqa: E731
    fronts = [Front(s, engine, [13.2, FRONT - wide], -90, wide, high, m["brick"]),
              Front(s, engine, [13.2, FRONT], 0, 8.0, high, m["brick"])]
    for front in fronts:
        rows_of_windows(front, m, [1.6, 4.0, 6.4], (0, 1), lit)
        front.build("HouseAcross")
        front.cornice(high)
    s.box("HouseAcrossRoof", [8, 0.2, 9], [17.2, high + 0.1, FRONT - 4.5], m["base"])


def shop(s, engine, m, night):
    """Lit by day too: a shop behind glass is dark against the street."""
    z = FRONT

    def put(name, recipe, x, y, depth, turn=0, scale=1.0):
        s.model(name, model(engine, "street/" + recipe), [x, y, z + depth], turn, scale, props=MANY)

    put("ShopFront", "shopfront", 0, KERB, 0)
    put("ShopDoor", "shop_door", SHOP_DOOR, KERB, 0)
    put("Display", "pottery_display", 0, KERB + 0.06, -0.62)
    s.box("ShopFloor", [5, 0.1, 4], [0, KERB, z - 2.35], m["shop_floor"])
    s.box("ShopBack", [5, 3, 0.1], [0, 1.6, z - 4.3], m["shop_wall"])
    s.box("ShopCeiling", [5, 0.1, 4], [0, KERB + 2.9, z - 2.35], m["white"])
    for x in (-2.5, 2.2):
        s.box("ShopSide", [0.1, 3, 4], [x, 1.6, z - 2.35], m["shop_wall"])
    for x in (-2.15, -0.72, 0.72, 2.1):
        s.box("ShelfSide", [0.035, 2.3, 0.36], [x, 1.32, z - 4.02], m["wood"], bevel=0.004, props=MANY)
    for level in range(4):
        y = 0.42 + level * 0.56
        s.box("Shelf", [4.25, 0.035, 0.34], [-0.02, y, z - 4.0], m["wood"], bevel=0.004)
        for i in range(3):
            put("Pottery", "pottery_row", (i - 1) * 1.43, y + 0.018, -4.0, turn=180 * ((i + level) % 2),
                scale=0.93)
    for x in (-1.2, 1.2):
        s.rod("ShopLampCord", 0.008, 0.5, [x, KERB + 2.62, z - 1.6], m["iron"], segments=6)
        s.rod("ShopLampShade", 0.3, 0.16, [x, KERB + 2.3, z - 1.6], m["lamp_lit"], segments=24)
        s.lamp("ShopLight", "point", [x, KERB + 2.1, z - 1.6], SHOP_LAMP, 3.4 if night else 9, 7, {"light.bake": 1})

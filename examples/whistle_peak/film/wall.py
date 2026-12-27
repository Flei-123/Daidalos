"""The wall of televisions on the road before the gate: the film's first picture."""
from greybox import WOOD

COLUMNS, ROWS = 4, 3
CASE_WIDTH, CASE_HEIGHT = 0.72, 0.62    # of greybox's television
FOOT = 0.45                             # the height of the plank the lowest row stands on
MIDDLE = (0.0, 40.0)                    # x and z

# Other views of the star, far below the ground where she stands: name, eye, look, degrees.
VIEWS = (("StarClose", [0.05, -59.08, 1.25], [0.0, -59.14, 0.0], 30),
         ("StarAside", [1.3, -58.75, 1.7], [0.0, -59.45, 0.0], 40))
# What is wrong with a set: which view it shows instead, or how its picture fails.
SHOWS = {"Wall1_1": "StarClose", "Wall2_2": "StarClose", "Wall0_0": "StarAside", "Wall3_1": "StarAside"}
DEAD = ("Wall3_2",)                     # never comes on
FLICKERS = {"Wall0_2": (2.3, 2.9, 3.2, 4.3), "Wall2_0": (2.5, 3.6), "Wall3_0": (3.9,)}  # seconds it drops out, after it woke and apart
SWITCHES = {"Wall1_0": (2.6, "StarClose"), "Wall0_1": (3.4, "StarAside"), "Wall2_1": (4.1, "StarClose")}


def names():
    """Screen names in the order they wake: from the middle of the wall outwards."""
    def distance(cell):
        column, row = cell
        return (abs(column - (COLUMNS - 1) / 2) + abs(row - 1) * 1.3, row, column)
    cells = [(column, row) for row in range(ROWS) for column in range(COLUMNS)]
    return ["Wall%d_%d" % cell for cell in sorted(cells, key=distance)]


def add_views(place):
    for view, eye, look, degrees in VIEWS:
        place.add(view, kind="camera", position=eye, look_at=look, props={"camera.fov": degrees})


def add_wall(place):
    add_views(place)
    x, z = MIDDLE
    step_x, step_y = CASE_WIDTH + 0.06, CASE_HEIGHT + 0.07
    with place.wearing({"material": "timber.daimat"}):
        for row in range(ROWS):
            place.ornament("WallPlank%d" % row, [COLUMNS * step_x + 0.2, 0.06, 0.55], [x, FOOT + row * step_y - 0.04, z], WOOD)
        for side in (-1, 1):
            place.ornament("WallPost%+d" % side, [0.1, FOOT + ROWS * step_y, 0.1],
                           [x + side * (COLUMNS * step_x / 2 + 0.08), (FOOT + ROWS * step_y) / 2, z], WOOD)
    for column in range(COLUMNS):
        for row in range(ROWS):
            position = [x + (column - (COLUMNS - 1) / 2) * step_x, FOOT + CASE_HEIGHT / 2 + row * step_y, z]
            name = "Wall%d_%d" % (column, row)
            place.television(name, position, turn=(column * 3 + row * 5) % 7 - 3)
            if name in SHOWS:
                place.order("scene.set", project=place.project, scene=place.scene, node=name,
                            props={"screen.source": SHOWS[name]})


def brightness_keys(name, at):
    """One set comes on at `at`, with a stutter, and drops out where FLICKERS says."""
    keys = ["0:0", "%.2f:1.6" % at, "%.2f:0.2" % (at + 0.07), "%.2f:1.2" % (at + 0.13)]
    for gone in FLICKERS.get(name, ()):
        keys += ["%.2f:0.08" % gone, "%.2f:1.5" % (gone + 0.09), "%.2f:1.15" % (gone + 0.16)]
    return " ".join(keys)


def wake_tracks(start, step):
    """Film tracks: one set after the other comes on, and some change what they show."""
    text = ""
    for number, name in enumerate(names()):
        if name not in DEAD:
            text += "  %s.screen.brightness ease=hold %s\n" % (name, brightness_keys(name, start + number * step))
    for name, (at, view) in SWITCHES.items():
        text += "  %s.screen.source ease=hold 0:Tilly %.2f:%s\n" % (name, at, view)
    return text

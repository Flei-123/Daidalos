"""The wall of televisions on the road before the gate: the film's first picture."""
from greybox import WOOD

COLUMNS, ROWS = 4, 3
CASE_WIDTH, CASE_HEIGHT = 0.72, 0.62    # of greybox's television
FOOT = 0.45                             # the height of the plank the lowest row stands on
MIDDLE = (0.0, 40.0)                    # x and z


def names():
    """Screen names in the order they wake: from the middle of the wall outwards."""
    def distance(cell):
        column, row = cell
        return (abs(column - (COLUMNS - 1) / 2) + abs(row - 1) * 1.3, row, column)
    cells = [(column, row) for row in range(ROWS) for column in range(COLUMNS)]
    return ["Wall%d_%d" % cell for cell in sorted(cells, key=distance)]


def add_wall(place):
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
            place.television("Wall%d_%d" % (column, row), position, turn=(column * 3 + row * 5) % 7 - 3)


def wake_tracks(start, step):
    """Film tracks: one set after the other comes on."""
    return "".join("  %s.screen.brightness ease=hold 0:0 %.2f:1.6 %.2f:0.2 %.2f:1.2\n" % (name, at, at + 0.07, at + 0.13)
                   for name, at in ((name, start + number * step) for number, name in enumerate(names())))

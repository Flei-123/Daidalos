"""Houses and rooms put together from the parts of examples/models/park_kit."""
import math

from greybox import WARM

KIT = "park_kit/"
SHOP_WIDTH, SHOP_HEIGHT = 9.8, 3.3          # a ground floor of the kit
WINDOWS = (-2.8, 2.8)                       # middles of its two shop windows, along the front
BENCH = 0.87                                # where goods stand
DRIFT = 3.3                                 # metres of edge one snow_drift covers
PANEL = 1.5                     # width of the model wainscot
INSIDE = 0.15                   # from the middle of a wall to its face
# what plain blocks wear, see GROUNDS in build.py
PAPER, PLASTER, BOARDS, CARPET, CONCRETE, SNOW_SKIN = (
    {"material": name + ".daimat"} for name in ("paper", "plaster", "timber", "carpet", "concrete", "snow"))


class Front:
    """The front of a house. `along` runs to the right as seen from the street, `out` towards it."""

    def __init__(self, place, name, foot, turn):
        self.place, self.name, self.foot, self.turn, self.parts = place, name, foot, turn, 0

    def at(self, along, y=0.0, out=0.0):
        angle = math.radians(self.turn)
        return [self.foot[0] + along * math.cos(angle) + out * math.sin(angle), y,
                self.foot[1] - along * math.sin(angle) + out * math.cos(angle)]

    def put(self, recipe, along=0.0, y=0.0, out=0.0, scale=1.0, turn=0, **more):
        self.parts += 1
        self.place.model("%s_%d" % (self.name, self.parts), KIT + recipe, self.at(along, y, out), self.turn + turn, scale, **more)


def shop(front, ground, upper, sign, goods, panes=("panes_whole", "panes_whole"), ice="icicles_a", sign_scale=1.0, sign_up=0.10, crooked=0):
    """`panes`: the glass of the two windows. `crooked`: degrees the sign hangs askew."""
    front.put(ground)
    front.put(upper, y=SHOP_HEIGHT)
    front.put(sign, y=SHOP_HEIGHT + sign_up, out=0.06, scale=sign_scale, tilt=crooked)
    for along, glass in zip(WINDOWS, panes):
        front.put(glass, along)
    for along, wares in zip(WINDOWS, goods):
        front.put(wares, along, BENCH, -0.16)
    for i in range(4):
        front.put(ice if i % 2 else "icicles_b", -3.65 + i * 2.43, SHOP_HEIGHT - 0.04, 0.26, turn=180 * (i % 2))


def shop_lights(front, group, middle, number):
    """Bulbs along the cornice with one lamp for their light, a lamp behind either window, part of the group of lights at `middle`."""
    def beside(position):
        return [a - b for a, b in zip(position, middle)]
    place = front.place
    place.model("%sString" % front.name, KIT + "garland_facade", front.at(0, SHOP_HEIGHT - 0.10, 0.33), front.turn, part="cable")
    place.lit(group, "garland_facade", beside(front.at(0, SHOP_HEIGHT - 0.10, 0.33)), front.turn, number=number)
    for i, along in enumerate(WINDOWS):
        place.add("%sWindow%d" % (front.name, i), kind="light", position=beside(front.at(along, 2.35, -0.35)), intensity=4.5, range=3.2,
                  parent=group, props={"light.color": WARM})
    place.add("%sFacade" % front.name, kind="light", position=beside(front.at(0, SHOP_HEIGHT - 0.25, 1.3)), intensity=3.2, range=6.5,
              parent=group, props={"light.color": WARM})


def panelling(theatre, name, start, end, turn, gaps=()):
    """Wainscot along a wall whose face runs from `start` to `end`; `gaps` as (from, to) in metres from its start."""
    length = math.dist(start, end)
    count = round(length / PANEL)
    ahead = [(end[0] - start[0]) / length, (end[1] - start[1]) / length]
    for i in range(count):
        at = (i + 0.5) * length / count
        if not any(low - PANEL / 2 < at < high + PANEL / 2 for low, high in gaps):
            theatre.model("%sPanel%d" % (name, i), KIT + "wainscot", [start[0] + ahead[0] * at, 0, start[1] + ahead[1] * at], turn)


def drift_height(number):
    """Where the `number`th snow_drift of a row lies. Its tongues are 5 cm high: any deeper and the ruled edge of the way shows again."""
    return 0.01 - 0.015 * (number * 3 % 4)


def way_edges(place, name, start, end, half):
    """Snow that creeps over both edges of a way from `start` to `end`, (x, z) each: its tongues point inwards."""
    length = math.dist(start, end)
    ahead = [(end[0] - start[0]) / length, (end[1] - start[1]) / length]
    count = round(length / DRIFT)
    for side in (-1, 1):
        out = [side * ahead[1], -side * ahead[0]]
        inwards = math.degrees(math.atan2(-out[0], -out[1]))
        for i in range(count):
            wander = (i * 5 + side) % 4 - 1.5
            along, away = (i + 0.5) * length / count + 0.2 * wander, half + 0.38 + 0.08 * wander
            place.model("%s%d_%d" % (name, side, i), KIT + "snow_drift",
                        [start[0] + ahead[0] * along + out[0] * away, drift_height(i), start[1] + ahead[1] * along + out[1] * away],
                        turn=inwards + 5 * wander, scale=0.88 + 0.11 * (i * 7 % 4))

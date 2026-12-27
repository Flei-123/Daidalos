"""The coaster's line as the film uses it: by the metre, in the numbers of the park scene."""
import math

import coaster
from surroundings import LAKE_SCENE

_LINE = None


def _points():
    global _LINE
    if _LINE is None:
        _LINE = [(p[0] - LAKE_SCENE[0], p[1], p[2] - LAKE_SCENE[1]) for _, p, *_ in coaster.line()]
    return _LINE


def index(metres):
    return max(0, min(len(_points()) - 2, int(metres / coaster.SPAN)))


def point(metres):
    """The line at so many metres from its beginning."""
    i = index(metres)
    share = max(0.0, min(1.0, metres / coaster.SPAN - i))
    a, b = _points()[i], _points()[i + 1]
    return [a[k] + (b[k] - a[k]) * share for k in range(3)]


def heading(metres):
    """Unit direction of travel."""
    a, b = point(metres - 0.6), point(metres + 0.6)
    length = math.dist(a, b) or 1
    return [(b[k] - a[k]) / length for k in range(3)]


def rotation(metres):
    """Degrees of pitch and yaw that point a node's front (-z) along the line."""
    x, y, z = heading(metres)
    return [math.degrees(math.atan2(y, math.hypot(x, z))), math.degrees(math.atan2(-x, -z)), 0]

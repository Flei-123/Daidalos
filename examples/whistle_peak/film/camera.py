"""Camera and node tracks that are computed, as lines of a film file."""
from film import track

UP = 1                                  # index of y


def keys(target, seconds, value_at, step=0.25):
    """`value_at(second)` as keys of `target`, evenly run through."""
    count = max(1, int(round(seconds / step)))
    points = ("%.2f:%.2f,%.2f,%.2f" % (at, *value_at(at)) for at in (seconds * k / count for k in range(count + 1)))
    return "  %s ease=linear %s\n" % (target, " ".join(points))


def beside(metres, right=0.0, up=0.0):
    """A point next to the line: `right` of the way of travel, `up` above the rail."""
    x, y, z = track.point(metres)
    hx, _, hz = track.heading(metres)
    flat = (hx * hx + hz * hz) ** 0.5 or 1
    return [x - hz / flat * right, y + up, z + hx / flat * right]


def ramp(target, start, end, seconds):
    """A number that goes from `start` to `end` over `seconds` and stays there."""
    return "  %s 0:%g %.2f:%g\n" % (target, start, seconds, end)


def between(start, end, share):
    return [a + (b - a) * share for a, b in zip(start, end)]

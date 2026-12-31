"""The shapes of the course, made of boxes: a driver comes from +Z of a place and drives towards its -Z."""
import math

GROUND = [0.42, 0.43, 0.45]
FILL = [0.2, 0.21, 0.23]
SLAB = 0.25                     # metres thick
COLUMN = 1.5                    # metres of way one filling column carries
OVERLAP = 0.02                  # metres neighbours reach into each other, so that no seam shows


def angles(pitch, turn, roll):
    """What `scene.add` takes (about X, then Y, then Z) for: roll about the way, climb by `pitch`, then turn left."""
    # A quarter turn exactly has no single answer in these angles.
    p, a, r = math.radians(pitch), math.radians(turn + 1e-5), math.radians(roll)
    m00 = math.cos(a) * math.cos(r) + math.sin(a) * math.sin(p) * math.sin(r)
    m10 = math.cos(p) * math.sin(r)
    m20 = math.cos(a) * math.sin(p) * math.sin(r) - math.sin(a) * math.cos(r)
    m21 = math.sin(a) * math.sin(r) + math.cos(a) * math.sin(p) * math.cos(r)
    m22 = math.cos(a) * math.cos(p)
    return [math.degrees(math.atan2(m21, m22)), math.degrees(math.asin(-m20)), math.degrees(math.atan2(m10, m00))]


class Place:
    """A spot on the ground with a heading; `ahead` metres go to its -Z, `side` metres to its right."""

    def __init__(self, builder, name, x, z, yaw=0.0):
        self.builder, self.name, self.x, self.z, self.yaw = builder, name, x, z, yaw
        self.count = 0

    def at(self, ahead, height, side=0.0):
        turn = math.radians(self.yaw)
        x, z = side, -ahead
        return [self.x + x * math.cos(turn) + z * math.sin(turn), height, self.z - x * math.sin(turn) + z * math.cos(turn)]

    def add(self, position, size, material, rotation=(0, 0, 0), motion="static", surface="asphalt", **more):
        self.count += 1
        props = dict({"material": "ground/%s.daimat" % material}, **more.pop("props", {}))
        if motion == "static":
            props["rigidbody.surface"] = surface
        pitch, turn, roll = rotation
        self.builder.add("%s%d" % (self.name, self.count), position=position, size=size, motion=motion,
                         rotation=angles(pitch, turn + self.yaw, roll), props=props, **more)

    def plank(self, start, end, width, material, side=0.0, **more):
        """A slab whose top runs from one (ahead, height) to the other."""
        run, rise = end[0] - start[0], end[1] - start[1]
        length, slope = math.hypot(run, rise), math.atan2(rise, run)
        down = SLAB / 2
        ahead = (start[0] + end[0]) / 2 + math.sin(slope) * down
        height = (start[1] + end[1]) / 2 - math.cos(slope) * down
        self.add(self.at(ahead, height, side), [width, SLAB, length + OVERLAP], material, (math.degrees(slope), 0, 0), **more)

    def track(self, points, width, material, side=0.0, filled=True, **more):
        """Planks along a profile of (ahead, height), standing on filled columns."""
        for start, end in zip(points, points[1:]):
            self.plank(start, end, width, material, side, **more)
            if filled:
                self.fill(start, end, width - 0.1, side)

    def fill(self, start, end, width, side):
        steps = max(1, math.ceil((end[0] - start[0]) / COLUMN))
        for i in range(steps):
            low, high = ((start[0] + (end[0] - start[0]) * k / steps, start[1] + (end[1] - start[1]) * k / steps)
                         for k in (i, i + 1))
            top = min(low[1], high[1]) - SLAB * 0.8
            if top > 0.05:
                self.add(self.at((low[0] + high[0]) / 2, top / 2, side), [width, top, high[0] - low[0]], "fill")


def arc(radius, degrees, steps, start=(0.0, 0.0)):
    """A curve that leaves the ground level and steepens, as (ahead, height)."""
    return [(start[0] + radius * math.sin(math.radians(degrees * i / steps)),
             start[1] + radius * (1 - math.cos(math.radians(degrees * i / steps)))) for i in range(steps + 1)]


def back(points, away):
    """The same profile coming down again, its foot `away` metres ahead."""
    return [(away - ahead, height) for ahead, height in reversed(points)]


def table_top(place):
    up = [(0, 0), (9, 2.2)]
    place.track(up + back(up, 28), 7, "ramp")


def gap_jump(place, gap=13.0):
    up = arc(32, 20, 8)
    place.track(up, 7, "ramp")
    lip = up[-1]
    place.track([(lip[0] + gap, lip[1] - 0.3), (lip[0] + gap + 5, lip[1] - 0.3), (lip[0] + gap + 23, 0)], 9, "ramp_landing")


def pipe(builder, name, x, z, radius=6.0, flat=7.0, length=60.0, degrees=78):
    """A half pipe that runs along Z; its walls are quarter pipes turned to the side."""
    for sign, wall in ((-1, "Left"), (1, "Right")):
        wall = Place(builder, name + wall, x + sign * flat / 2, z - length / 2, yaw=-90 * sign)
        curve = arc(radius, degrees, 16)
        wall.track(curve, length, "pipe")
        top = curve[-1]
        wall.track([(top[0], top[1]), (top[0] + 2.5, top[1])], length, "fill")


def spine(place, width=12):
    """Two quarter pipes back to back: up one side, down the other."""
    up = arc(7, 52, 12)
    foot = up[-1][0] * 2 + 1.0
    place.track(up + back(up, foot), width, "ramp")


def quarter(place, width):
    """One tall wall that throws a car back the way it came."""
    up = arc(8, 80, 18)
    place.track(up, width, "pipe")
    top = up[-1]
    place.track([top, (top[0] + 2.5, top[1])], width, "fill")


def rollers(place, waves=6, length=10.0, height=0.65):
    steps = 10 * waves
    points = [(length * waves * i / steps, height * (1 - math.cos(2 * math.pi * waves * i / steps)) / 2) for i in range(steps + 1)]
    place.track(points, 8, "ramp_landing", filled=False)


def fun_box(builder, name, x, z, run=8.0, height=1.7, top=8.0):
    """A platform with a ramp on each of its four sides."""
    builder.add(name, position=[x, height / 2, z], size=[top, height, top], motion="static", props={"material": "ground/pipe.daimat"})
    for yaw in (0, 90, 180, 270):
        side = Place(builder, "%s%d_" % (name, yaw), x, z, yaw)
        side.track([(-top / 2 - run, 0), (-top / 2, height)], top, "ramp" if yaw % 180 else "ramp_landing")


def tube(place, radius=5.0, length=45.0, sides=24):
    """A full pipe lying on the ground, 1 cm above it: two faces in one plane flicker."""
    for i in range(sides):
        angle = 2 * math.pi * i / sides
        middle = radius + SLAB / 2
        width = 2 * math.pi * middle / sides + 0.1
        place.add(place.at(length / 2, 0.01 + radius - middle * math.cos(angle), middle * math.sin(angle)), [width, SLAB, length],
                  "loop_a" if i % 2 else "pipe", (0, 0, math.degrees(angle)))


def teardrop(wide, tight, steps):
    """Once around, as (ahead, height, climb in degrees, way): wide where a car comes in fast, tight at the top, so
    that it is pressed down all the way round and not crushed at the foot."""
    points, ahead, height, way, turned = [], 0.0, 0.0, 0.0, 0.0
    fine = 40
    for i in range(steps * fine):
        curvature = 1 / wide + (1 / tight - 1 / wide) * (1 - math.cos(turned)) / 2
        # equal steps of angle, not of way: small planks where the curve is tight
        angle = 2 * math.pi / (steps * fine)
        length = angle / curvature
        turned += angle
        ahead += length * math.cos(turned - angle / 2)
        height += length * math.sin(turned - angle / 2)
        way += length
        if i % fine == fine // 2:
            points.append((ahead, height, math.degrees(turned), way))
    return points, way


RAIL, RAIL_FREE = 0.6, 5          # metres high; planks without one at either end
SLICK = {"rigidbody.friction": 0.05}


def loop(builder, name, x, z, wide=17.0, tight=6.5, width=6.0, steps=96):
    """The way out lies beside the way in. The loop stands a little askew, so that whoever does not steer gets around;
    smooth rails keep a car on it that slides."""
    points, whole = teardrop(wide, tight, steps)
    # seen from the side the way down crosses the way up: there they have to be a width apart
    crossing = next(way for ahead, _, _, way in points if ahead > points[-1][0] / 2)
    shift = (width + 1.0) * whole / (whole - 2 * crossing)
    place = Place(builder, name, x, z, yaw=math.degrees(math.asin(shift / whole)))
    for i, (ahead, height, climb, way) in enumerate(points):
        before, after = points[max(0, i - 1)][3], points[min(steps - 1, i + 1)][3]
        slope, side = math.radians(climb), shift * way / whole
        length = (after - before) / (2 if 0 < i < steps - 1 else 1) + 0.15

        def part(above, aside, size, material, **more):
            place.add(place.at(ahead - math.sin(slope) * above, height + math.cos(slope) * above, side + aside),
                      [*size, length], material, (climb, 0, 0), **more)

        # a car that lands on its roof or its belly slides down instead of sticking
        part(-SLAB / 2, 0, (width, SLAB), "loop_a" if i // 2 % 2 else "loop_b", props=SLICK)
        if RAIL_FREE <= i < steps - RAIL_FREE:
            for aside in (-width / 2 - 0.1, width / 2 + 0.1):
                part(RAIL / 2 - SLAB / 2, aside, (0.2, RAIL + SLAB), "pipe", props=SLICK)


def leaning(place, lean, width, turn, spot, piece, climb, material):
    """One plank of a way that leans to the left, its low edge on the ground; climb: how fast its middle rises."""
    height = width / 2 * math.sin(lean) - SLAB / 2 * math.cos(lean) + 0.01
    place.add(place.at(spot[0], height, spot[1]), [width, SLAB, piece], material,
              angles(math.degrees(climb), math.degrees(turn), math.degrees(lean)))


def swell(share, edge):
    """0 at both ends of a way, 1 between them, without a kink; and how steep it is there."""
    near = min(share, 1 - share) / edge
    if near >= 1:
        return 1.0, 0.0
    return near * near * (3 - 2 * near), 6 * near * (1 - near) / edge * (1 if share < 0.5 else -1)


def bank(place, radius=28.0, width=11.0, tilt=32.0, degrees=180, steps=90):
    """A steep curve to the left; it swells out of the ground and sinks back into it."""
    way = radius * math.radians(degrees)
    for i in range(steps):
        share = (i + 0.5) / steps
        turn, (part, change) = math.radians(degrees * share), swell(share, 0.35)
        lean = math.radians(tilt) * part
        away = radius + width / 2 * math.cos(lean)
        climb = math.atan(width / 2 * math.cos(lean) * math.radians(tilt) * change / (way * away / radius))
        leaning(place, lean, width, turn, (away * math.sin(turn), away * math.cos(turn) - radius),
                (radius + width) * math.radians(degrees) / steps + 0.1, climb, "ramp" if i // 2 % 2 else "ramp_landing")


def lying_logs(place, spots, width, material):
    """Round bars across the way: (ahead, radius, how much of it shows, side, turn)."""
    for ahead, radius, shows, side, turn in spots:
        place.add(place.at(ahead, shows - radius, side), [2 * radius, width, 2 * radius], material, (0, turn, 90), kind="cylinder")


def washboard(place):
    lying_logs(place, [(1.1 * i, 0.16, 0.07, 0, 0) for i in range(26)], 6, "ramp")
    lying_logs(place, [(40 + 7 * i, 0.55, 0.10 + 0.03 * i, 0, 0) for i in range(5)], 6, "ramp_landing")


def twist(place):
    """Humps left and right in turn: one wheel up, the other down."""
    hump = [(1.6 * i / 6, 0.2 * math.sin(math.pi * i / 6)) for i in range(7)]
    for k in range(10):
        side = 0.9 if k % 2 else -0.9
        place.track([(2.2 * k + ahead, height) for ahead, height in hump], 1.5, "ramp", side, filled=False)


def logs(place, dice):
    spots = [(1.7 * i, dice.uniform(0.18, 0.3), dice.uniform(0.06, 0.15), dice.uniform(-0.5, 0.5), dice.uniform(-28, 28))
             for i in range(14)]
    lying_logs(place, spots, 6.5, "log")


def stairs(place, steps=18, tread=0.6, rise=0.1):
    for i in range(steps):
        height = rise * (i + 1)
        place.add(place.at(tread * (i + 0.5), height / 2), [6, height, tread], "ramp")
    top, reach = rise * steps, tread * steps
    place.add(place.at(reach + 3, top / 2), [6, top, 6], "fill")
    place.track([(reach + 6, top), (reach + 18, 0)], 6, "ramp_landing")


def hills(place, percents, width=6.0, top=5.0):
    """Climbs of growing steepness onto one platform, in percent as on a road sign."""
    longest = top / (min(percents) / 100)
    for i, percent in enumerate(percents):
        run, side = top / (percent / 100), i * width
        place.track([(longest - run, 0), (longest, top)], width - 0.15, "ramp" if i % 2 else "ramp_landing", side)
    wide = width * len(percents)
    middle = wide / 2 - width / 2
    place.track([(longest, top), (longest + 14, top), (longest + 44, 0)], wide, "pipe", middle)


def side_slope(place, lean, length=36.0, width=9.0, piece=1.0):
    """A straight way that leans over to the left and back."""
    steps = round(length / piece)
    for i in range(steps):
        part, change = swell((i + 0.5) / steps, 0.35)
        angle = math.radians(lean) * part
        climb = math.atan(width / 2 * math.cos(angle) * math.radians(lean) * change / length)
        leaning(place, angle, width, 0, ((i + 0.5) * piece, width / 2 * (math.cos(angle) - 1)), piece + 0.1, climb, "pipe")

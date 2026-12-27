"""The big wheel and the chair swing on the meadow east of the square, lit from the moment the organ
is answered. Recipes are made here; scripts/ride.js turns them. Numbers of the park scene."""
import math
import os

from greybox import WARM
from recipe_parts import beam, cable, write

FAIRGROUND = (26.0, 68.0, -48.0, -8.0)      # west, east, north, south: levelled and kept free of trees
WHEEL, WHEEL_TURN = (54.0, -34.0), -58      # the wheel's plane looks west-south-west and east-north-east
RADIUS, HUB, DEPTH = 15.0, 17.5, 1.1        # of the wheel, its axle above the ground, half its width
GONDOLAS, SPOKES, BULB_STEP = 12, 12, 1.3
SWING = (35.0, -19.0)
MAST, CROWN, CHAIN, FLARE, CHAIRS = 9.0, 5.2, 4.6, 34, 14      # metres, metres, metres, degrees, seats
RIDE_BULB, RIDE_SHINE = 0.16, 5.0       # a lamp of true size is less than a pixel from across the park
RIDE_GLOW = [1.0, 0.45, 0.12]


def ring(radius, z=0.0, y=0.0, steps=48):
    """Points around the z axis."""
    return [[radius * math.cos(math.tau * i / steps), y + radius * math.sin(math.tau * i / steps), z] for i in range(steps)]


def floor_ring(radius, height, steps=32):
    return [[x, height, z] for x, z, _ in ring(radius, steps=steps)]


def hoop(points, thick):
    return {"type": "loft", "closed": True, "path": points, "radius": thick, "segments": 5, "rings": len(points)}


def wheel_parts():
    """Both rims, their spokes and the ties between them; the axle is the origin."""
    steel, red = [], []
    for z in (-DEPTH, DEPTH):
        red.append(hoop(ring(RADIUS, z), 0.14))
        steel.append(hoop(ring(RADIUS * 0.6, z, steps=32), 0.07))
        for i in range(SPOKES * 2):
            x, y, _ = ring(RADIUS, steps=SPOKES * 2)[i]
            steel.append(beam([0, 0, z * 0.6], [x, y, z], 0.055, 4))
    for x, y, _ in ring(RADIUS, steps=SPOKES):
        steel.append(beam([x, y, -DEPTH], [x, y, DEPTH], 0.09, 5))
    red.append(beam([0, 0, -DEPTH - 0.5], [0, 0, DEPTH + 0.5], 0.8, 12))
    return steel, red


def frame_parts():
    """Two A-frames that carry the axle, and their feet; the ground below the axle is the origin."""
    legs = []
    for z in (-DEPTH - 1.0, DEPTH + 1.0):
        for side in (-1, 1):
            legs.append(beam([side * 7.0, -0.4, z * 1.5], [0, HUB, z], 0.3, 8))
        legs.append(beam([-3.9, HUB * 0.44, z * 1.28], [3.9, HUB * 0.44, z * 1.28], 0.16, 6))
    return legs


def gondola_parts():
    """An open car with a pointed roof, hanging from the pin at the origin."""
    cream = [beam([0, -1.85, 0], [0, -1.15, 0], 0.95, 10)]
    red = [{"type": "lathe", "profile": [[0, -0.35], [1.15, -0.8], [1.1, -0.86], [0, -0.55]], "segments": 10}]
    steel = [beam([x, -1.2, z], [x * 0.9, -0.62, z * 0.9], 0.045, 4) for x in (-0.62, 0.62) for z in (-0.62, 0.62)]
    steel.append(beam([0, -0.4, 0], [0, 0, 0], 0.07, 5))
    return steel, red, cream


def mast_parts():
    return [beam([0, -0.3, 0], [0, MAST, 0], 0.55, 10), beam([0, -0.3, 0], [0, 0.5, 0], 2.6, 24)]


def swing_parts():
    """Canopy, chains and seats as they fly at full speed; the top of the mast is the origin."""
    red = [{"type": "lathe", "profile": [[0, 2.2], [CROWN * 0.55, 1.1], [CROWN, 0.1], [CROWN, -0.05], [0, 0.6]], "segments": 28}]
    cream = [hoop(floor_ring(CROWN, -0.25), 0.3), beam([0, 2.1, 0], [0, 3.2, 0], 0.18, 6)]
    steel, seats = [], []
    flare = math.radians(FLARE)
    for i in range(CHAIRS):
        way = math.tau * i / CHAIRS
        out, along = (math.cos(way), math.sin(way)), (-math.sin(way), math.cos(way))

        def spot(reach, drop, aside=0.0):
            return [out[0] * reach + along[0] * aside, -drop, out[1] * reach + along[1] * aside]

        hang, low = CROWN - 0.4, CROWN - 0.4 + CHAIN * math.sin(flare)
        drop = CHAIN * math.cos(flare)
        for aside in (-0.28, 0.28):
            steel.append(beam(spot(hang, 0.2, aside), spot(low, drop, aside), 0.025, 3))
        seats.append(beam(spot(low, drop, -0.34), spot(low, drop, 0.34), 0.13, 6))
        seats.append(beam(spot(low + 0.12, drop), spot(low - 0.1, drop - 0.6), 0.1, 5))
    return steel, red, cream + seats


def _solid(folder, name, **colours):
    """One model of the painted parts; `colours`: material name to shapes."""
    parts = [(material + ".daimat", shapes, {}) for material, shapes in colours.items()]
    return write(folder, name, parts, [0, 0, 0], [0.4, 0.12])


def recipes(folder):
    os.makedirs(folder, exist_ok=True)
    steel, red = wheel_parts()
    out = {"wheel": _solid(folder, "big_wheel", rail=steel, paint_red=red),
           "frame": _solid(folder, "big_wheel_frame", paint_cream=frame_parts())}
    steel, red, cream = gondola_parts()
    out["gondola"] = _solid(folder, "gondola", rail=steel, paint_red=red, paint_cream=cream)
    steel, red, cream = swing_parts()
    out["swing"] = _solid(folder, "swing_top", rail=steel, paint_red=red, paint_cream=cream)
    out["mast"] = _solid(folder, "swing_mast", paint_cream=mast_parts())
    return out


def gondola_place(number):
    way = math.tau * (number + 0.5) / GONDOLAS
    return [RADIUS * math.cos(way), RADIUS * math.sin(way), 0]


def add_rides(place, moved=(0.0, 0.0), flag="theatre"):
    """`moved`: what the scene adds to x and z. `flag`: what switches them on."""
    made = recipes(os.path.join(place.project, "recipes"))
    add_wheel(place, made, (WHEEL[0] + moved[0], WHEEL[1] + moved[1]), flag)
    add_swing(place, made, (SWING[0] + moved[0], SWING[1] + moved[1]), flag)


def _lit(place, group, position, flag, lamps):
    place.mark(group, position, "lamps.js{flag=%s}" % flag)
    for i, (offset, intensity, reach) in enumerate(lamps):
        place.add("%sLamp%d" % (group, i), kind="light", position=offset, intensity=intensity, range=reach, parent=group,
                  props={"light.color": WARM})


def wheel_wires():
    """An inner ring and the spokes, as runs of hooks in the wheel's plane."""
    spokes = ring(1.0, steps=SPOKES)
    inner = " ".join("%.1f,%.1f,0" % (x * RADIUS * 0.6, y * RADIUS * 0.6) for x, y, _ in spokes + spokes[:1])
    return "|".join([inner] + ["%.1f,%.1f,0 %.1f,%.1f,0" % (x * 2, y * 2, x * 13.8, y * 13.8) for x, y, _ in spokes])


def _strung(place, name, parent, position, radius, wires, rotation=(0, 0, 0)):
    """Bulbs that turn with the ride: large, or they vanish seen from across the park."""
    place.add(name, kind="lights", parent=parent, position=position, rotation=list(rotation),
              props={"lights.ring": radius, "lights.points": wires, "lights.sag": 0, "lights.spacing": BULB_STEP,
                     "lights.size": RIDE_BULB, "lights.color": RIDE_GLOW, "lights.brightness": RIDE_SHINE,
                     "lights.lamps": 0})


def add_wheel(place, made, at, flag):
    x, z = at
    place.add("WheelStand", kind="empty", position=[x, 0, z], rotation=[0, WHEEL_TURN, 0])
    place.model("WheelFrame", made["frame"], [0, 0, 0], parent="WheelStand")
    place.mark("WheelGround", [x, 0, z])
    place.add("Wheel", kind="empty", position=[0, HUB, 0], parent="WheelStand",
              script="ride.js{axis=z,speed=0.12,flag=%s,hung=Gondola}" % flag)
    place.model("WheelRim", made["wheel"], [0, 0, 0], parent="Wheel")
    for number in range(GONDOLAS):
        place.model("Gondola%d" % number, made["gondola"], gondola_place(number), parent="Wheel")
    _lit(place, "WheelLights", [x, HUB, z], flag, [([-9, -7, 6], 26, 24), ([9, -7, -6], 26, 24)])
    for face, z in enumerate((-DEPTH - 0.16, DEPTH + 0.16)):
        _strung(place, "WheelString%d" % face, "Wheel", [0, 0, z], RADIUS, wheel_wires())


def add_swing(place, made, at, flag):
    x, z = at
    place.model("SwingMast", made["mast"], [x, 0, z])
    place.add("SwingTop", kind="empty", position=[x, MAST, z], script="ride.js{axis=y,speed=0.7,flag=%s}" % flag)
    place.model("SwingCanopy", made["swing"], [0, 0, 0], parent="SwingTop")
    _lit(place, "SwingLights", [x, MAST, z], flag, [([0, -2.5, 4], 14, 14), ([0, -2.5, -4], 14, 14)])
    _strung(place, "SwingRim", "SwingTop", [0, 0.25, 0], CROWN + 0.32, "", rotation=[90, 0, 0])
    _strung(place, "SwingCrown", "SwingTop", [0, -1.2, 0], CROWN * 0.55, "", rotation=[90, 0, 0])

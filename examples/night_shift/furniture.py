"""Recipes of what stands in the pump room: the glass riser, the pump, the bench, the switchboard,
the locker, the lamps and small things. Metres, feet at y = 0, front to +z."""
import math

from forms import disc, gauge, handwheel, hoop, lying, recipe
from parts import around, bolts, box, part, pipe, ring

BORE, GLASS = 0.20, 0.028                                # metres: inner radius and wall of the riser
RISER = (0.62, 1.70)                                     # where its glass begins, and how long it is
PUMP_TOP = 0.98


def riser():
    """A stub from the floor, the glass, and the way out through the ceiling."""
    low, length = RISER
    outer = BORE + GLASS
    high = low + length
    flanges, heads = [], []
    for i, y in enumerate((low - 0.10, high)):
        flanges += [ring(BORE, outer + 0.085, y, 0.048, 48), ring(BORE, outer + 0.085, y + 0.054, 0.048, 48)]
        heads.append(bolts("heads%d" % i, outer + 0.05, y + 0.102, 12, 0.016, 0.02))
        heads.append(bolts("nuts%d" % i, outer + 0.05, y - 0.02, 12, 0.016, 0.02))
    tube = {"type": "lathe", "closed": True, "segments": 96, "profile": [[BORE, low], [outer, low], [outer, high], [BORE, high]]}
    collars = [ring(outer + 0.001, outer + 0.022, y, 0.045, 64, 0.006) for y in (low + 0.03, high - 0.075)]
    stub = {"type": "lathe", "segments": 48, "profile": [[0, 0], [0.34, 0], [0.34, 0.03], [0.25, 0.05], [0.235, 0.09], [0.235, 0.46], [0.25, 0.52], [0, 0.52]]}
    head = {"type": "lathe", "segments": 48, "at": [0, high + 0.102, 0], "profile": [[0, 0], [0.25, 0], [0.235, 0.06], [0.17, 0.16], [0.15, 0.24], [0.15, 0.48], [0, 0.48]]}
    rods = [pipe([around(outer + 0.05, a, low - 0.05), around(outer + 0.05, a, high + 0.05)], 0.011, 10) for a in (30, 150, 270)]
    plate = [box([0.15, 0.09, 0.004], [0, 0.32, 0.238], 0.001)]
    return recipe("riser", [part("tube", "glass", tube), part("flanges", "green", *flanges), part("collars", "brass", *collars),
                            part("stub", "blue", stub), part("head", "blue", head), part("rods", "steel", *rods), part("plate", "brass", *plate)] + heads, 2048, 16)


def pump():
    """Motor, coupling and housing in a row along x; on top a gauge and the valve that is being worked on."""
    motor = lying(disc(0.215, 0, 0.56, segments=48, bevel=0.02)) | {"at": [-0.72, 0.46, 0]}
    fins = [lying(ring(0.21, 0.243, 0, 0.010, 48, 0.003)) | {"at": [-0.66 + 0.034 * i, 0.46, 0]} for i in range(13)]
    cover = lying(disc(0.225, 0, 0.09, segments=48, bevel=0.03)) | {"at": [-0.80, 0.46, 0]}
    shaft = [lying(disc(r, 0, w, segments=24)) | {"at": [x, 0.46, 0]} for r, x, w in ((0.045, -0.16, 0.30), (0.10, -0.06, 0.05), (0.10, 0.0, 0.05))]
    volute = [lying(disc(0.27, 0, 0.20, segments=56, bevel=0.05)) | {"at": [0.12, 0.46, 0]}, lying(disc(0.16, 0, 0.12, segments=40, bevel=0.02)) | {"at": [0.31, 0.46, 0]}]
    neck = [disc(0.10, 0.62, 0.16, (0.22, 0, 0)), disc(0.155, 0.78, 0.03, (0.22, 0, 0)), disc(0.155, 0.814, 0.03, (0.22, 0, 0)), disc(0.085, 0.84, 0.10, (0.22, 0, 0))]
    intake = [lying(ring(0.10, 0.17, 0, 0.03, 40)) | {"at": [x, 0.46, 0]} for x in (0.44, 0.474)]
    heads = [{**disc(0.013, 0, 0.018, segments=6), "at": [0.22 + 0.125 * math.cos(a), 0.844, 0.125 * math.sin(a)]} for a in (i * math.pi / 4 for i in range(8))]
    heads += [lying(disc(0.012, 0, 0.018, segments=6)) | {"at": [0.32, 0.46 + 0.235 * math.cos(a), 0.235 * math.sin(a)]} for a in (i * math.pi / 5 for i in range(10))]
    bed = [box([1.75, 0.10, 0.09], [-0.12, 0.13, s * 0.24], 0.01) for s in (-1, 1)] + [box([0.09, 0.08, 0.55], [x, 0.04, 0], 0.008) for x in (-0.85, 0.0, 0.62)]
    feet = [box([0.34, 0.12, 0.42], [x, 0.23, 0], 0.02) for x in (-0.45, 0.22)]
    box_ = [box([0.2, 0.15, 0.16], [-0.44, 0.735, 0], 0.012)]
    conduit = [pipe([[-0.44, 0.74, -0.08], [-0.46, 0.72, -0.2], [-0.5, 0.4, -0.30], [-0.5, 0.05, -0.34], [-0.5, 0.02, -0.7]], 0.016, 10, 30)]
    stem = [pipe([[0.22, 0.90, 0], [0.22, PUMP_TOP + 0.03, 0]], 0.014, 12)]
    case, face, marks, needle = gauge([0.02, 0.86, 0.02], 0.055, 118)
    spout = [pipe([[0.14, 0.86, 0.0], [0.06, 0.80, 0.0], [0.02, 0.80, 0.02]], 0.012, 10, 10)]
    return recipe("pump", [part("motor", "blue", motor, *fins, cover), part("shaft", "steel", *shaft), part("volute", "green", *volute, *neck),
                           part("intake", "green", *intake), part("heads", "steel", *heads), part("bed", "iron", *bed), part("feet", "iron", *feet),
                           part("box", "grey", *box_), part("conduit", "cable", *conduit), part("stem", "steel", *stem),
                           part("wheel", "red", *handwheel(0.12, [0.22, PUMP_TOP + 0.02, 0])), part("gauge", "brass", case, *spout),
                           part("face", "dial", face), part("marks", "black", *marks), part("needle", "needle", needle)], 2048, 16)


def link():
    """The line from the pump along the floor to the riser, in the metres of the room."""
    path = [[0.2, 0.46, 0.34], [0.2, 0.44, 0.62], [0.12, 0.16, 0.78], [-0.3, 0.12, 0.80], [-1.9, 0.12, 0.80], [-2.33, 0.12, 0.62], [-2.35, 0.13, 0.1], [-2.35, 0.24, -0.68]]
    collars = [lying(ring(0.075, 0.125, 0, 0.022, 28)) | {"at": [x, 0.12, 0.80]} for x in (-1.0, -0.974)]
    shoes = [box([0.06, 0.05, 0.2], [x, 0.025, 0.80], 0.006) for x in (-0.55, -1.65)]
    return recipe("link", [part("line", "blue", pipe(path, 0.075, 20, 60), *collars), part("shoes", "iron", *shoes)], 1024)


def bench():
    legs = [box([0.055, 0.86, 0.055], [x, 0.43, z], 0.006) for x in (-0.88, 0.88) for z in (-0.26, 0.26)]
    rails = [box([1.8, 0.05, 0.04], [0, y, z], 0.005) for y in (0.18, 0.83) for z in (-0.26, 0.26)]
    top = [box([1.9, 0.045, 0.125], [0, 0.885, -0.258 + 0.129 * i], 0.006) for i in range(5)]
    shelf = [box([1.76, 0.02, 0.52], [0, 0.21, 0], 0.003)]
    back = [box([1.9, 0.75, 0.018], [0, 1.42, -0.31], 0.004)]
    pegs = []
    for i, x in enumerate((-0.78, -0.62, -0.47, -0.33, -0.20, 0.35, 0.5, 0.66, 0.8)):      # spanners in a row, longest first
        long = 0.34 - 0.025 * (i % 5)
        pegs += [box([0.022, long, 0.008], [x, 1.62 - long / 2, -0.292], 0.003), {**ring(0.012, 0.026, 0, 0.010, 20, 0.002), "rotate": [90, 0, 0], "at": [x, 1.64, -0.297]},
                 {**ring(0.014, 0.030, 0, 0.010, 6, 0.002), "rotate": [90, 0, 0], "at": [x, 1.62 - long - 0.01, -0.297]}]
    vise = [box([0.16, 0.10, 0.12], [-0.68, 0.96, 0.18], 0.012), box([0.13, 0.09, 0.03], [-0.68, 1.04, 0.24], 0.006), box([0.13, 0.09, 0.03], [-0.68, 1.04, 0.32], 0.006)]
    screw = [pipe([[-0.68, 0.98, 0.2], [-0.68, 0.98, 0.42]], 0.012, 10), pipe([[-0.76, 0.98, 0.415], [-0.60, 0.98, 0.415]], 0.006, 8)]
    return recipe("bench", [part("legs", "green", *legs, *rails), part("top", "wood", *top), part("shelf", "steel", *shelf), part("back", "grey", *back),
                            part("pegs", "steel", *pegs), part("vise", "blue", *vise), part("screw", "steel", *screw)], 2048)


def switchboard():
    """A steel cabinet on the wall: six dials, a row of lamps, levers and name plates."""
    body = [box([1.55, 1.25, 0.24], [0, 1.45, 0.12], 0.012)]
    doors = [box([0.74, 0.50, 0.012], [s * 0.38, 1.12, 0.245], 0.004) for s in (-1, 1)]
    cases, faces, marks, needles = [], [], [], []
    for i, turn in enumerate((95, 130, 62, 150, 20, 108)):
        case, face, lines, needle = gauge([-0.62 + 0.248 * i, 1.86, 0.24], 0.085, turn)
        cases.append(case), faces.append(face), marks.extend(lines), needles.append(needle)
    bezels = [{**ring(0.014, 0.022, 0, 0.012, 20, 0.002), "rotate": [90, 0, 0], "at": [-0.65 + 0.118 * i, 1.63, 0.24]} for i in range(12)]
    def lamp(i):
        return {**disc(0.0145, 0, 0.012, segments=16, bevel=0.004), "rotate": [90, 0, 0], "at": [-0.65 + 0.118 * i, 1.63, 0.24]}
    levers, plates = [], []
    for i in range(6):
        x = -0.60 + 0.24 * i
        levers += [box([0.07, 0.15, 0.03], [x, 1.48, 0.25], 0.006)]
        plates += [box([0.09, 0.022, 0.003], [x, 1.58, 0.242], 0.0005), box([0.12, 0.028, 0.003], [-0.62 + 0.248 * i, 1.735, 0.242], 0.0005)]
    grips = [pipe([[-0.60 + 0.24 * i, 1.48, 0.26], [-0.60 + 0.24 * i, 1.48 + (0.05 if i % 3 else -0.05), 0.33]], 0.009, 10) for i in range(6)]
    knobs = [{"type": "lathe", "segments": 14, "at": [-0.60 + 0.24 * i, 1.465 + (0.05 if i % 3 else -0.05), 0.335], "profile": [[0, 0], [0.012, 0.003], [0.016, 0.015], [0.012, 0.027], [0, 0.03]]} for i in range(6)]
    conduits = [pipe([[x, 2.07, 0.09], [x, 2.55, 0.09], [x + 0.02, 2.88, 0.09]], 0.022, 12, 8) for x in (-0.6, -0.5, -0.4, 0.1, 0.55, 0.62)]
    return recipe("switchboard", [part("body", "grey", *body, *doors), part("cases", "iron", *cases, *bezels, *levers), part("faces", "dial", *faces),
                                  part("marks", "black", *marks), part("needles", "needle", *needles), part("plates", "enamel", *plates),
                                  part("grips", "steel", *grips), part("knobs", "red", *knobs), part("conduits", "grey", *conduits),
                                  part("green", "lit_green", *[lamp(i) for i in (0, 1, 2, 4, 5, 7, 8, 10)]), part("amber", "lit_amber", *[lamp(i) for i in (3, 6, 9, 11)])], 2048)


def locker():
    body = [box([0.9, 1.85, 0.48], [0, 1.0, 0.24], 0.01)] + [box([0.42, 1.74, 0.014], [s * 0.225, 1.0, 0.486], 0.005) for s in (-1, 1)]
    vents = [box([0.22, 0.010, 0.012], [s * 0.225, 1.62 + 0.035 * i, 0.494], 0.002) for s in (-1, 1) for i in range(5)]
    handles = [box([0.018, 0.13, 0.03], [s * 0.06, 1.05, 0.505], 0.005) for s in (-1, 1)]
    feet = [box([0.06, 0.08, 0.06], [x, 0.04, z], 0.004) for x in (-0.4, 0.4) for z in (0.06, 0.42)]
    return recipe("locker", [part("body", "green", *body), part("vents", "iron", *vents, *feet), part("handles", "steel", *handles)])


def cage_lamp(name, bulb):
    """A bulkhead lamp that hangs from y = 0 in its cage; `#bulb` is the glowing glass alone."""
    base = [disc(0.085, -0.055, 0.055, segments=32), disc(0.065, -0.085, 0.032, segments=32)]
    glass = {"type": "lathe", "segments": 28, "at": [0, -0.25, 0], "profile": [[0, 0], [0.025, 0.005], [0.043, 0.03], [0.05, 0.07], [0.048, 0.13], [0.04, 0.165], [0, 0.165]]}
    wires = []
    for i in range(6):
        a = 2 * math.pi * i / 6
        wires.append(pipe([[r * math.cos(a), y, r * math.sin(a)] for r, y in ((0.066, -0.07), (0.075, -0.16), (0.062, -0.25), (0.03, -0.285), (0.0, -0.29))], 0.0035, 6, 16))
    wires += [hoop(0.077, 0.0035, (0, -0.13, 0), segments=6), hoop(0.070, 0.0035, (0, -0.22, 0), segments=6)]
    return recipe(name, [part("base", "iron", *base), part("wires", "steel", *wires), part("bulb", bulb, glass)], 512)


def small_things():
    mug = [{"type": "lathe", "segments": 32, "profile": [[0, 0], [0.037, 0], [0.040, 0.004], [0.041, 0.09], [0.037, 0.09], [0.035, 0.012], [0, 0.010]]},
           pipe([[0.040, 0.072, 0], [0.066, 0.066, 0], [0.068, 0.035, 0], [0.040, 0.022, 0]], 0.005, 8, 16)]
    coffee = [disc(0.0345, 0.068, 0.002, segments=24, bevel=0.0005)]
    bucket = [{"type": "lathe", "segments": 40, "profile": [[0, 0], [0.11, 0], [0.145, 0.25], [0.152, 0.255], [0.150, 0.262], [0.141, 0.256], [0.106, 0.008], [0, 0.008]]}]
    handle = [pipe([[-0.148, 0.24, 0], [-0.11, 0.17, 0.11], [0, 0.14, 0.158], [0.11, 0.17, 0.11], [0.148, 0.24, 0]], 0.004, 6, 24)]
    hose = [hoop(0.21 + 0.012 * (i % 3), 0.017, (0.004 * i, 0.01 * (i % 2), 0.05 + 0.034 * i), False, 20, 10) for i in range(4)]
    hook = [box([0.10, 0.05, 0.2], [0, 0.17, 0.09], 0.008)]
    rag = {"type": "drape", "size": [0.34, 0.42], "cell": 0.014, "thickness": 0.002, "steps": 260, "seed": 4, "on_surface": True, "from": [0, 1.0, 0], "turn": 20}
    rail = [pipe([[-0.2, 0.9, 0], [0.2, 0.9, 0]], 0.012, 10)]
    notes = [box([w, h, 0.0015], [x, y, 0.002], 0.0004, [0, 0, turn]) for w, h, x, y, turn in ((0.21, 0.297, 0, 0, 1.5), (0.21, 0.297, 0.25, 0.03, -2), (0.105, 0.148, 0.02, -0.26, 5))]
    scribble = [box([0.13 - 0.03 * ((i * 5) % 4), 0.004, 0.0006], [x, y + 0.10 - 0.018 * i, 0.0034], 0.0001, [0, 0, turn]) for x, y, turn in ((-0.01, 0, 1.5), (0.24, 0.03, -2)) for i in range(11)]
    return [recipe("mug", [part("mug", "enamel", *mug), part("coffee", "black", *coffee)], 256), recipe("bucket", [part("bucket", "steel", *bucket), part("handle", "iron", *handle)], 512),
            recipe("hose", [part("hose", "cable", *hose), part("hook", "red", *hook)], 256), recipe("rag", [part("rail", "steel", *rail), part("rag", "cloth", rag)], 512),
            recipe("notes", [part("notes", "paper", *notes), part("scribble", "black", *scribble)], 256)]


def recipes():
    made = [riser(), pump(), link(), bench(), switchboard(), locker(), cage_lamp("cage_lamp", "bulb"), cage_lamp("red_lamp", "bulb_red"), *small_things()]
    return {recipe_["name"]: recipe_ for recipe_ in made}

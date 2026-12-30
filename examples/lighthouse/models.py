"""Model recipes of the film (docs/MODELLING.md), written as data: rock, tower, lantern, lens, house, ship."""
import math

BAND_HEIGHT = 5.2
TOWER_BASE = 4.0
TOWER_HEIGHT = 5 * BAND_HEIGHT
GALLERY = TOWER_BASE + TOWER_HEIGHT


def paint(color, roughness=0.7, metallic=0.0, layers=()):
    return {"color": color, "roughness": roughness, "metallic": metallic, "layers": list(layers)}


def stains(color, scale, seed, amount=0.7):
    return {"color": color, "strength": amount, "mask": {"noise_scale": scale, "noise": 0.55, "seed": seed}}


MATERIALS = {
    "white": paint([0.62, 0.60, 0.55], layers=[stains([0.40, 0.39, 0.36], 1.6, 3)]),
    "red": paint([0.30, 0.035, 0.025], 0.55, layers=[stains([0.18, 0.03, 0.025], 1.2, 5)]),
    "iron": paint([0.025, 0.028, 0.03], 0.45, 0.7),
    "brass": paint([0.55, 0.38, 0.12], 0.3, 1.0),
    "rock": paint([0.060, 0.055, 0.050], 0.85, layers=[stains([0.105, 0.095, 0.080], 3.0, 7), stains([0.022, 0.022, 0.020], 1.1, 9)]),
    "stone": paint([0.20, 0.18, 0.15], 0.9, layers=[stains([0.11, 0.10, 0.09], 0.7, 11)]),
    "roof": paint([0.07, 0.03, 0.025], 0.6),
    "hull": paint([0.035, 0.04, 0.05], 0.55, 0.3),
}


def recipe(name, parts, bake=512):
    used = {part["material"] for part in parts}
    return {"name": name, "materials": {key: MATERIALS[key] for key in used}, "parts": parts,
            "bake": {"size": bake, "ao_rays": 12}}


def part(name, material, shape, **more):
    return dict({"name": name, "material": material, "shape": shape}, **more)


def lathe(profile, segments=40, closed=False):
    return {"type": "lathe", "profile": profile, "segments": segments, "closed": closed}


def box(size):
    return {"type": "box", "size": size}


def around(count, radius, height):
    return [[radius * math.cos(2 * math.pi * i / count), height, radius * math.sin(2 * math.pi * i / count)]
            for i in range(count)]


def ring(radius, height, thickness):
    points = around(24, radius, height)
    return {"type": "loft", "path": points, "radius": thickness, "segments": 8, "closed": True}


def rock():
    blobs = [([0, -1.0, 0], [13, 5.2, 11]), ([9, -1.5, 4], [7, 3.6, 6]), ([-10, -1.8, -2], [8, 3.4, 7]),
             ([3, -2.0, -9], [8, 3.2, 6]), ([-4, -2.2, 10], [6, 2.8, 5])]
    nodes = [{"shape": "ellipsoid", "at": at, "radii": radii, "op": "union", "smooth": 1.2} for at, radii in blobs]
    nodes.append({"shape": "box", "at": [0, 8.0, 0], "half": [20, 4.0, 20], "op": "subtract", "smooth": 0.8})
    crags = [{"pattern": "cells", "scale": 3.5, "amount": 0.9, "seed": 4},
             {"pattern": "ridged", "scale": 1.6, "amount": 0.45, "octaves": 3, "seed": 8}]
    return recipe("rock", [part("rock", "rock", {"type": "sdf", "cell": 0.45, "blend": 1.0, "nodes": nodes},
                                displace=crags, triangles=14000)], 1024)


def tower_radius(height):
    return 3.7 - 1.3 * height / TOWER_HEIGHT


def tower():
    parts = []
    for i in range(5):
        low, high = i * BAND_HEIGHT, (i + 1) * BAND_HEIGHT
        profile = [[tower_radius(low), low], [tower_radius(high), high]]
        parts.append(part("band %d" % i, "red" if i % 2 else "white", lathe(profile)))
    parts.append(part("plinth", "stone", lathe([[0, -0.6], [4.4, -0.6], [4.2, 0.7], [3.6, 0.8]])))
    for i in range(1, 5):
        height = i * BAND_HEIGHT - 2.4
        place = [0, height, tower_radius(height) - 0.05]
        parts.append(part("window %d" % i, "iron", box([0.6, 1.0, 0.2]), at=place))
    parts.append(part("door", "iron", box([1.2, 2.2, 0.3]), at=[0, 1.8, 3.5]))
    return recipe("tower", parts, 1024)


def lantern():
    """Gallery, glazing posts and dome; origin on the top of the tower."""
    deck = lathe([[0, 0], [3.3, 0], [3.35, 0.35], [0, 0.35]])
    parts = [part("deck", "iron", deck),
             part("rail", "iron", ring(3.15, 1.45, 0.06)),
             part("rail mid", "iron", ring(3.15, 0.95, 0.04)),
             part("rail posts", "iron", box([0.08, 1.1, 0.08]), copies=around(20, 3.15, 0.9)),
             part("sill", "white", lathe([[2.15, 0.35], [2.3, 0.35], [2.3, 0.95], [2.15, 0.95]], closed=True)),
             part("posts", "iron", box([0.09, 2.8, 0.09]), copies=around(10, 2.22, 2.3)),
             part("lintel", "iron", ring(2.22, 3.7, 0.11)),
             part("dome", "red", lathe([[2.55, 3.7], [2.45, 4.0], [1.9, 4.65], [1.0, 5.1], [0.25, 5.3], [0, 5.32]])),
             part("finial", "brass", lathe([[0.18, 5.25], [0.08, 5.6], [0.24, 5.85], [0.05, 6.1], [0.03, 6.7], [0, 6.72]], 16))]
    return recipe("lantern", parts)


def lens_frame():
    """The brass that holds the glass rings; origin in the middle of the lens."""
    parts = [part("pedestal", "brass", lathe([[0, -1.75], [0.7, -1.75], [0.45, -1.5], [0.16, -1.35], [0.16, -1.0],
                                              [0.6, -0.92], [0, -0.9]], 32)),
             part("crown", "brass", lathe([[0, 0.92], [0.42, 0.9], [0.2, 1.05], [0.05, 1.2], [0, 1.2]], 32)),
             part("struts", "brass", box([0.04, 1.84, 0.04]), copies=around(6, 0.78, 0.0))]
    for i, height in enumerate((-0.9, 0.9)):
        parts.append(part("hoop %d" % i, "brass", ring(0.6, height, 0.04)))
    return recipe("lens_frame", parts)


def lens_glass():
    """Prism rings of a Fresnel lens: a belt in the middle, rings that lean in above and below."""
    parts = []
    for i in range(-6, 7):
        height = i * 0.13
        radius = 0.80 - 0.011 * i * i / 2.0
        profile = [[radius - 0.06, height - 0.05], [radius + 0.035, height], [radius - 0.06, height + 0.05]]
        parts.append({"name": "prism %d" % i, "material": "glass", "shape": lathe(profile, 40, True)})
    glass = {"color": [0.82, 0.93, 0.90], "roughness": 0.03, "transparency": 0.96, "thickness": 0.05}
    return {"name": "lens_glass", "materials": {"glass": {"gradient": [[0, glass["color"]], [1, glass["color"]]],
                                                          "roughness": glass["roughness"],
                                                          "transparency": glass["transparency"],
                                                          "thickness": glass["thickness"]}}, "parts": parts}


def house():
    parts = [part("walls", "white", box([6.0, 3.0, 4.2]), at=[0, 1.5, 0]),
             part("roof", "roof", {"type": "wedge", "size": [6.4, 1.6, 2.4]}, at=[0, 3.8, 1.2]),
             part("roof back", "roof", {"type": "wedge", "size": [6.4, 1.6, 2.4]}, at=[0, 3.8, -1.2], rotate=[0, 180, 0]),
             part("chimney", "stone", box([0.6, 1.6, 0.6]), at=[1.9, 4.2, -0.4])]
    return recipe("house", parts)


def ship():
    hull = {"type": "sdf", "cell": 0.5, "blend": 0.4, "nodes": [
        {"shape": "ellipsoid", "at": [0, 2.0, 0], "radii": [22, 4.5, 5]},
        {"shape": "box", "at": [0, 8.2, 0], "half": [25, 4.4, 8], "op": "subtract"}]}
    parts = [part("hull", "hull", hull, triangles=3000),
             part("house", "white", box([9, 4.0, 6]), at=[-9, 5.6, 0]),
             part("bridge", "white", box([5, 2.0, 7]), at=[-9, 8.6, 0]),
             part("funnel", "red", lathe([[1.3, 0], [1.1, 3.2], [0, 3.2]], 20), at=[-13, 7.4, 0]),
             part("mast", "iron", box([0.3, 9, 0.3]), at=[10, 8.0, 0])]
    return recipe("ship", parts)


ALL = (rock, tower, lantern, lens_frame, lens_glass, house, ship)

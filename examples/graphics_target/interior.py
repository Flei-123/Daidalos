"""A furnished living room, late afternoon: low sun through one window, a floor
lamp and a small table lamp already on. 5.2 x 4.4 x 2.6 m, origin on the floor
in the middle, the window in the -x wall."""
from assets import material as m
from assets import model, photo
from stage import MANY

SCENE = "scenes/interior.daidalos"
LAMPLIGHT = [1.0, 0.79, 0.56]
CAMERAS = {
    "Overview": ([2.25, 1.45, 1.95], [-1.6, 0.85, -1.2]),
    "Window": ([1.6, 1.3, -1.75], [-2.6, 1.05, 0.55]),
    "Mirror": ([-0.75, 1.4, 0.95], [2.5, 1.3, -0.6]),
}


def materials():
    return {
        "plaster": photo("plaster", "ambientcg/Wallpaper001A", [0.80, 0.775, 0.725]),
        "accent": photo("accent", "ambientcg/Wallpaper001A", [0.17, 0.255, 0.235]),
        "ceiling": m("ceiling", [0.84, 0.83, 0.80], 0.95),
        "parquet": photo("parquet", "polyhaven/herringbone_parquet", roughness=0.3, gloss_map=False),
        "white": m("white", [0.80, 0.79, 0.76], 0.42),
        "brass": m("brass", [0.72, 0.52, 0.26], 0.26, metallic=1),
        "glass": m("glass", [0.9, 0.95, 0.93], 0.03, transparency=0.96),
        "mirror": m("mirror", [0.92, 0.93, 0.93], 0.03, metallic=1),
    }


def shell(s, m):
    s.box("Floor", [5.6, 0.2, 4.8], [0, -0.1, 0], m["parquet"])
    s.box("Ceiling", [5.6, 0.2, 4.8], [0, 2.7, 0], m["ceiling"])
    s.box("WallBack", [5.6, 2.6, 0.2], [0, 1.3, -2.3], m["accent"])
    s.box("WallFront", [5.6, 2.6, 0.2], [0, 1.3, 2.3], m["plaster"])
    s.box("WallRight", [0.2, 2.6, 4.4], [2.7, 1.3, 0], m["plaster"])
    s.wall_with_openings("WallWindow", [0.2, 2.6, 4.4], [-2.7, 1.3, 0], m["plaster"],
                         [([0.4, 1.45, 1.8], [0, 0.225, 0])])
    # A little inside wall and ceiling: light shines through where two edges only touch.
    for name, y, high, deep, bevel in (("Skirting", 0.05, 0.14, 0.02, 0.006), ("Cornice", 2.59, 0.14, 0.06, 0.03)):
        for side in (-1, 1):
            s.box(name, [5.4, high, deep + 0.05], [0, y, side * (2.225 - deep / 2)], m["white"], bevel=bevel)
            s.box(name, [deep + 0.05, high, 4.6], [side * (2.625 - deep / 2), y, 0], m["white"], bevel=bevel)
    for x, y, z in ((-2.05, 0.3, 2.196), (0.28, 1.12, 2.196)):      # a socket, a switch by the door
        s.box("WallPlate", [0.085, 0.085, 0.008], [x, y, z], m["white"], bevel=0.003)


def window(s, m):
    s.box("Sill", [0.34, 0.035, 2.0], [-2.63, 0.79, 0], m["white"], bevel=0.008)
    for z in (-0.87, 0, 0.87):
        s.box("Mullion", [0.07, 1.45, 0.075], [-2.72, 1.525, z], m["white"], bevel=0.01)
    for y in (0.83, 2.22):
        s.box("Rail", [0.07, 0.075, 1.8], [-2.72, y, 0], m["white"], bevel=0.01)
    for z in (-0.435, 0.435):               # glazing bars
        s.box("Bar", [0.03, 0.028, 0.8], [-2.72, 1.86, z], m["white"], bevel=0.005)
    s.box("Pane", [0.008, 1.36, 1.72], [-2.72, 1.525, 0], m["glass"])
    s.rod("WindowHandle", 0.016, 0.11, [-2.665, 1.45, 0.02], m["brass"])
    s.rod("CurtainRod", 0.022, 2.9, [-2.5, 2.42, 0], m["brass"], rotation=(90, 0, 0))
    for side in (-1, 1):
        s.rod("Finial", 0.045, 0.045, [-2.5, 2.42, side * 1.46], m["brass"], rotation=(90, 0, 0))


def furniture(s, engine):
    """Everything that is a recipe of examples/models/room, model origin on the floor."""
    def put(name, recipe, at, turn=0, **args):
        s.model(name, model(engine, "room/" + recipe), at, turn, **args)

    put("Sofa", "sofa", [-0.35, 0, -1.62])
    put("Rug", "rug", [-0.3, 0, -0.35])
    put("CoffeeTable", "coffee_table", [-0.3, 0.012, -0.35], turn=12)
    put("Bookshelf", "bookshelf", [1.55, 0, -2.03])
    for x, y in ((1.20, 0.0935), (1.18, 0.5135), (1.91, 0.5135), (1.52, 0.9335), (1.92, 1.3535), (1.22, 1.7735)):
        put("Books", "books", [x, y, -2.02], props=MANY)
    put("Sideboard", "sideboard", [2.38, 0, 0.75], turn=-90)
    put("TableLamp", "table_lamp", [2.38, 0.65, 1.25], turn=40)
    put("FloorLamp", "floor_lamp", [-1.95, 0, -1.75])
    put("Radiator", "radiator", [-2.49, 0, 0], turn=90)
    put("Houseplant", "houseplant", [-2.0, 0, 1.55], turn=70)
    put("Prints", "prints", [-0.38, 1.62, -2.2])
    put("Door", "panel_door", [-0.55, 0, 2.2], turn=180, props=MANY)
    for side in (-1, 1):
        put("Curtain", "curtain", [-2.5, 2.385, side * 1.17], turn=90 if side > 0 else -90, props=MANY)
    s.model("Armchair", model(engine, "armchair"), [1.5, 0, -0.5], turn=-62)


def mirror(s, m):
    z = 0.75
    s.rod("MirrorFrame", 0.92, 0.035, [2.58, 1.45, z], m["brass"], rotation=(0, 0, 90), segments=64)
    s.rod("Mirror", 0.87, 0.012, [2.562, 1.45, z], m["mirror"], rotation=(0, 0, 90), segments=64)


def lamps(s):
    s.lamp("TableLamp", "point", [2.22, 0.95, 1.25], LAMPLIGHT, 0.5, 5, {"light.bake": 1})
    x, z = -1.95, -1.75
    s.lamp("FloorLampUp", "spot", [x, 1.74, z], LAMPLIGHT, 2.2, 5, {"light.cone": 62, "light.bake": 1},
           look_at=[x, 2.6, z + 0.001])
    s.lamp("FloorLampDown", "spot", [x, 1.44, z], LAMPLIGHT, 2.6, 5, {"light.cone": 58, "light.bake": 1},
           look_at=[x, 0, z + 0.001])


def build(s, engine):
    m = materials()
    for part in (shell, window, mirror):
        part(s, m)
    furniture(s, engine)
    lamps(s)
    s.lamp("Sun", "sun", [0, 0, 0], [1.0, 0.85, 0.68], 4.8, 1, look_at=[-3.4, 2.05, 0.75])
    s.surroundings("sky_picture=library/polyhaven/wide_street_01/wide_street_01.hdr sky_turn=138 "
                   "sky_brightness=1.7 exposure=1.85 shadow_extent=9 fog=0")
    s.reflections("RoomReflections", [0, 1.3, 0], [5.2, 2.6, 4.4])
    for name, (eye, target) in CAMERAS.items():
        s.camera(name, eye, target)

"""A street corner, by day and on a wet night. The road runs along x with its
kerb at z = 0, the side street leaves it at x = 6; x = 0, z = -2.6 is the middle
of the shop front. A corner to judge light by, not a kit to build cities from."""
from assets import material as m
from assets import aged, glowing, model, photo
from houses import FRONT, KERB, corner_house, house_across, next_house, shop
from stage import MANY

DAY, NIGHT = "scenes/street_day.daidalos", "scenes/street_night.daidalos"
CAMERAS = {
    "Corner": ([9.6, 1.65, 7.2], [-0.6, 1.9, -1.4]),
    "Car": ([2.9, 1.15, 5.3], [-1.9, 0.75, 0.6]),
    "Sidewalk": ([3.1, 1.6, -0.55], [-7.5, 1.2, -1.3]),
}
STREET_LAMP = [1.0, 0.66, 0.34]
HEADLIGHT, NEON = [1.0, 0.93, 0.8], [1.0, 0.12, 0.38]
NEON_ON_WALL = [1.0, 0.34, 0.46]            # paler than the tube: gilt letters must not turn red
LAMPS = (4.9, -9.4)
TREES = ((-6.5, 20), (-13.4, 140))


def materials(engine):
    return {
        "road": aged(engine, "worn_road", 8, [0.95, 0.95, 0.97]),
        "patch": photo("patch", "polyhaven/clean_asphalt", [0.52, 0.52, 0.54]),
        "tar": m("tar", [0.012, 0.012, 0.013], 0.35),
        "paving": photo("paving", "polyhaven/concrete_pavement_02", [0.86, 0.85, 0.82], metres=1.8),
        "kerb": photo("kerb", "polyhaven/painted_plaster_wall", [0.50, 0.49, 0.47], metres=2),
        "front": aged(engine, "rained_plaster", 12, [0.90, 0.75, 0.57]),
        "base": photo("base", "polyhaven/painted_plaster_wall", [0.30, 0.29, 0.28], metres=2),
        "brick": photo("brick", "polyhaven/red_brick_03", [1.0, 0.86, 0.76], metres=1.3),
        "shop_floor": photo("shop_floor", "polyhaven/wood_floor"),
        "shop_wall": m("shop_wall", [0.62, 0.55, 0.45], 0.9),
        "white": m("white", [0.72, 0.71, 0.68], 0.5),
        "marking": photo("marking", "polyhaven/painted_plaster_wall", [0.74, 0.74, 0.70], metres=1.3),
        "iron": m("iron", [0.05, 0.05, 0.052], 0.45, metallic=0.6),
        "wood": m("wood", [0.32, 0.18, 0.09], 0.5),
        "soil": m("soil", [0.055, 0.042, 0.032], 0.95),
        "room_dark": m("room_dark", [0.03, 0.03, 0.03], 0.9),
        "room_lit": glowing("room_lit", [0.9, 0.62, 0.34], 1.2),
        "lamp_lit": glowing("lamp_lit", [1.0, 0.8, 0.55], 11),
    }


def ground(s, m):
    s.box("Road", [44, 0.2, 8], [0, -0.1, 4], m["road"])
    s.box("SideRoad", [6, 0.2, 22], [9.5, -0.1, -11], m["road"])
    for name, wide, x in (("Paving", 28.3, -7.85), ("PavingFar", 9, 17.0)):
        s.box(name, [wide, KERB, 21.94], [x, KERB / 2, -11.09], m["paving"])
        for i in range(int(wide)):
            kerbstone(s, m, [x - wide / 2 + (i + 0.5) * wide / int(wide), -0.06], 0)
    for x in (6.36, 12.62):
        for i in range(21):
            kerbstone(s, m, [x, -0.7 - i], 90)
    s.box("PavingOpposite", [44, KERB, 6], [0, KERB / 2, 11.12], m["paving"])
    for i in range(44):
        kerbstone(s, m, [i - 21.5, 8.06], 0)
    for i in range(8):                      # the line in the middle of the road
        s.box("Marking", [2.0, 0.006, 0.12], [-19 + i * 5, 0.003, 4.1], m["marking"], props=MANY)
    for i in range(7):                      # a crossing over the side street
        s.box("Crossing", [0.42, 0.006, 2.4], [6.95 + i * 0.84, 0.003, -1.6], m["marking"], props=MANY)


def kerbstone(s, m, at, turn):
    s.box("Kerb", [0.992, KERB + 0.012, 0.14], [at[0], KERB / 2, at[1]], m["kerb"], bevel=0.018, turn=turn, props=MANY)


def wear(s, engine, m):
    """What years leave on a road: mended holes, lids, a gully, leaves in the gutter."""
    for x, z, wide, deep in ((0.9, 3.05, 1.9, 0.9), (5.0, 5.3, 1.2, 2.3), (-5.6, 2.7, 3.4, 0.7)):
        s.box("Seam", [wide + 0.07, 0.006, deep + 0.07], [x, 0.001, z], m["tar"])
        s.box("Patch", [wide, 0.012, deep], [x, 0.002, z], m["patch"], bevel=0.004)

    def put(name, recipe, at, turn=0):
        s.model(name, model(engine, "street/" + recipe), at, turn, props=MANY)

    put("Manhole", "drain_covers", [3.4, 0.004, 2.0], 25)
    put("Gully", "gully", [5.2, 0.003, 0.24])
    for x, z, y, turn in ((4.6, 0.24, 0, 0), (1.2, 0.2, 0, 180), (-5.4, 0.22, 0, 0), (-6.9, -1.2, KERB, 70),
                          (0.9, -2.1, KERB, 10), (3.0, -1.3, KERB, 200)):
        put("Leaves", "leaf_litter", [x, y + 0.004, z], turn)


def furniture(s, engine, m, night):
    def put(name, recipe, x, z, turn=0):
        s.model(name, model(engine, "street/" + recipe), [x, KERB, z], turn, props=MANY)

    for x in LAMPS:
        put("StreetLamp", "street_lamp", x, -0.45)
        s.rod("LampGlass", 0.42, 0.012, [x, KERB + 5.062, 0.7], m["lamp_lit" if night else "white"])
    put("Bin", "litter_bin", 3.6, -0.55)
    for i in range(3):
        put("Bollard", "bollard", 5.9, -1.2 - i * 1.4)
    put("Sign", "direction_sign", 5.75, -0.4)
    for x, turn in ((-2.15, 0), (2.1, 110)):
        put("Planter", "planter", x, FRONT + 0.42, turn)
    for x, turn in TREES:
        put("Tree", "tree", x, -0.95, turn)
        s.box("TreePit", [1.1, 0.02, 1.1], [x, KERB + 0.004, -0.95], m["soil"], bevel=0.004)
        for dx, dz, across in ((0, 0.59, 0), (0, -0.59, 0), (0.59, 0, 90), (-0.59, 0, 90)):
            s.box("TreePitEdge", [1.26, 0.06, 0.08], [x + dx, KERB + 0.005, -0.95 + dz], m["kerb"], bevel=0.01,
                  turn=across, props=MANY)


def night_lights(s):
    """Street lamps, headlights of the car, a neon tube on the fascia."""
    for x in LAMPS:
        s.lamp("StreetLight", "spot", [x, KERB + 5.0, 0.7], STREET_LAMP, 26, 16, {"light.cone": 68}, look_at=[x, 0, 0.701])
    for z in (0.61, 1.69):
        s.lamp("Headlight", "spot", [0.3, 0.535, z], HEADLIGHT, 5, 16, {"light.cone": 40}, look_at=[9, -0.3, z])
    # A tube is too thin for the baker's rays to find: lamps on it light the wall.
    tube, y, z = dict(material=glowing("neon", NEON, 9), props={"renderer.bake": 3}), KERB + 2.86, FRONT + 0.1
    for dy in (-0.19, 0.19):
        s.rod("Neon", 0.022, 3.6, [0, y + dy, z], rotation=(0, 0, 90), segments=10, **tube)
    for dx in (-1.8, 1.8):
        s.rod("Neon", 0.022, 0.38, [dx, y, z], segments=10, **tube)
    for x in (-1.6, -0.8, 0, 0.8, 1.6):
        s.lamp("NeonLight", "point", [x, y + 0.17, z + 0.02], NEON_ON_WALL, 0.3, 5, {"light.bake": 1})


def build(s, engine, night):
    m_ = materials(engine)
    ground(s, m_)
    wear(s, engine, m_)
    for part in (corner_house, next_house, house_across, shop, furniture):
        part(s, engine, m_, night)
    s.model("Car", model(engine, "coupe"), [-1.9, 0, 1.15], turn=90)
    if night:
        night_lights(s)
    s.reflections("Street", [1.5, 1.9, 3.0], [44, 24, 11.2])
    for name, (eye, target) in CAMERAS.items():
        s.camera(name, eye, target)


def build_day(s, engine):
    build(s, engine, night=False)
    s.surroundings("sky_picture=library/polyhaven/wide_street_01/wide_street_01.hdr sky_turn=230 "
                   "exposure=0.7 shadow_extent=26 fog=0.002")


def build_night(s, engine):
    build(s, engine, night=True)
    s.surroundings("sky_picture=library/polyhaven/potsdamer_platz/potsdamer_platz.hdr sky_brightness=0.115 "
                   "exposure=1.6 fog=0.006 fog_color=0.012,0.013,0.018 ground_fog=0.02 ground_fog_height=1.2 wet=1 rain=0.6")

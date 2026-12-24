"""A street corner, by day and on a wet night. The road runs along x with its
kerb at z = 0, the side street leaves it at x = 6; x = 0, z = -2.6 is the middle
of the shop front. A corner to judge light by, not a kit to build cities from."""
from assets import material as m
from assets import glowing, model, photo

DAY, NIGHT = "scenes/street_day.daidalos", "scenes/street_night.daidalos"
CAMERAS = {
    "Corner": ([9.6, 1.65, 7.2], [-0.6, 1.9, -1.4]),
    "Car": ([2.9, 1.15, 5.3], [-1.9, 0.75, 0.6]),
    "Sidewalk": ([3.1, 1.6, -0.55], [-7.5, 1.2, -1.3]),
}
STREET_LAMP, SHOP_LAMP = [1.0, 0.66, 0.34], [1.0, 0.82, 0.6]
HEADLIGHT, NEON = [1.0, 0.93, 0.8], [1.0, 0.12, 0.38]
KERB, FRONT, HOUSE_END = 0.14, -2.6, 4.2
FLOOR_HEIGHT = 3.0


def materials():
    return {
        "road": photo("road", "polyhaven/clean_asphalt", [0.72, 0.72, 0.74]),
        "side_road": photo("side_road", "polyhaven/asphalt_02", [0.8, 0.8, 0.82]),
        "paving": photo("paving", "polyhaven/painted_plaster_wall", [0.42, 0.41, 0.39], metres=3),
        "kerb": photo("kerb", "polyhaven/painted_plaster_wall", [0.50, 0.49, 0.47], metres=2),
        "front": photo("front", "polyhaven/painted_plaster_wall", [0.86, 0.72, 0.55], metres=3),
        "base": photo("base", "polyhaven/painted_plaster_wall", [0.30, 0.29, 0.28], metres=2),
        "neighbour": photo("neighbour", "polyhaven/painted_plaster_wall", [0.62, 0.66, 0.68], metres=3),
        "stone": photo("stone", "polyhaven/painted_plaster_wall", [0.85, 0.82, 0.76], metres=1.5),
        "shop_floor": photo("shop_floor", "polyhaven/wood_floor"),
        "shop_wall": m("shop_wall", [0.62, 0.55, 0.45], 0.9),
        "frame": m("frame", [0.035, 0.06, 0.05], 0.35),
        "white": m("white", [0.72, 0.71, 0.68], 0.5),
        "glass": m("glass", [0.7, 0.75, 0.74], 0.03, transparency=0.9),
        "dark_glass": m("dark_glass", [0.015, 0.018, 0.02], 0.04),
        "curtain": m("curtain", [0.55, 0.52, 0.46], 0.95),
        "marking": m("marking", [0.70, 0.70, 0.67], 0.7),
        "iron": m("iron", [0.05, 0.05, 0.052], 0.45, metallic=0.6),
        "zinc": m("zinc", [0.45, 0.46, 0.47], 0.42, metallic=1),
        "awning": m("awning", [0.42, 0.07, 0.05], 0.9),
        "wood": m("wood", [0.32, 0.18, 0.09], 0.5),
        "leaf": m("leaf", [0.06, 0.14, 0.04], 0.55),
        "bin": m("bin", [0.06, 0.12, 0.09], 0.4),
        "goods_a": m("goods_a", [0.55, 0.16, 0.08], 0.7),
        "goods_b": m("goods_b", [0.62, 0.48, 0.20], 0.7),
        "goods_c": m("goods_c", [0.14, 0.24, 0.32], 0.7),
        "sign_blue": m("sign_blue", [0.02, 0.10, 0.36], 0.35),
    }


def ground(s, m):
    s.box("Road", [44, 0.2, 8], [0, -0.1, 4], m["road"])
    s.box("SideRoad", [6, 0.2, 22], [9.5, -0.1, -11], m["side_road"])
    for name, wide, x in (("Paving", 28.3, -7.85), ("PavingFar", 9, 17.0)):
        s.box(name, [wide, KERB, 22], [x, KERB / 2, -11.12], m["paving"])
        s.box(name + "Kerb", [wide + 0.12, KERB + 0.01, 0.14], [x, KERB / 2, -0.06], m["kerb"], bevel=0.015)
    for x in (6.36, 12.62):
        s.box("SideKerb", [0.14, KERB + 0.01, 21.8], [x, KERB / 2, -11.0], m["kerb"], bevel=0.015)
    s.box("PavingOpposite", [44, KERB, 6], [0, KERB / 2, 11], m["paving"])
    for i in range(8):                      # the line in the middle of the road
        s.box("Marking", [2.0, 0.006, 0.12], [-19 + i * 5, 0.003, 4.1], m["marking"])
    for i in range(7):                      # a crossing over the side street
        s.box("Crossing", [0.42, 0.006, 2.4], [6.95 + i * 0.84, 0.003, -1.6], m["marking"])
    s.rod("Manhole", 0.66, 0.012, [3.4, 0.004, 2.7], m["iron"], segments=40)
    s.box("Drain", [0.5, 0.012, 0.32], [5.2, 0.004, 0.22], m["iron"])


def window(s, m, x, y, lit):
    """One upper window: frame, sill, panes, and a curtain or darkness behind."""
    z = FRONT
    s.box("WindowSill", [1.3, 0.07, 0.24], [x, y - 0.8, z + 0.06], m["stone"], bevel=0.008)
    s.box("WindowHead", [1.3, 0.12, 0.1], [x, y + 0.81, z + 0.04], m["stone"], bevel=0.008)
    for dx in (-0.5, 0, 0.5):
        s.box("WindowPost", [0.07, 1.5, 0.07], [x + dx, y, z - 0.12], m["white"], bevel=0.006)
    for dy in (-0.72, 0.3, 0.72):
        s.box("WindowRail", [1.0, 0.07, 0.07], [x, y + dy, z - 0.12], m["white"], bevel=0.006)
    s.box("WindowPane", [1.04, 1.48, 0.01], [x, y, z - 0.13], m["glass"])
    for side in (-1, 1):
        s.box("WindowCurtain", [0.3, 1.5, 0.05], [x + side * 0.36, y, z - 0.3], m["curtain"])
    s.box("WindowRoom", [1.3, 1.7, 0.02], [x, y, z - 0.75], m["room_lit" if lit else "room_dark"])


def house(s, m, night):
    wide, high = 13.2, FLOOR_HEIGHT * 3 + 0.9
    middle = HOUSE_END - wide / 2
    columns = [-7.2, -4.8, -2.4, 0.0, 2.4]
    floors = [KERB + FLOOR_HEIGHT * n + 1.75 for n in (1, 2)]
    openings = [([3.6, 2.3, 1], [0 - middle, KERB + 1.45 - high / 2, 0]),
                ([1.1, 2.3, 1], [2.9 - middle, KERB + 1.15 - high / 2, 0]),
                ([1.4, 1.3, 1], [-4.6 - middle, KERB + 1.75 - high / 2, 0])]
    openings += [([1.05, 1.5, 1], [x - middle, y - high / 2, 0]) for x in columns for y in floors]
    s.wall_with_openings("House", [wide, high, 0.3], [middle, high / 2, FRONT - 0.15], m["front"], openings)
    s.box("HouseSide", [0.3, high, 9], [HOUSE_END - 0.15, high / 2, FRONT - 4.8], m["front"])
    s.box("HouseRoof", [wide, 0.2, 9], [middle, high + 0.1, FRONT - 4.8], m["base"])
    s.box("Cornice", [wide + 0.4, 0.24, 0.5], [middle, high + 0.02, FRONT + 0.06], m["stone"], bevel=0.03)
    s.box("Band", [wide + 0.1, 0.16, 0.12], [middle, FLOOR_HEIGHT + 0.35, FRONT + 0.04], m["stone"], bevel=0.02)
    for x, w in ((-6.75, 4.5), (-2.95, 1.7), (2.05, 0.5), (3.85, 0.7)):
        s.box("Base", [w, 0.45, 0.08], [x, KERB + 0.22, FRONT + 0.02], m["base"], bevel=0.01)
    s.box("LowWindow", [1.4, 1.3, 0.02], [-4.6, KERB + 1.75, FRONT - 0.16], m["dark_glass"])
    s.box("LowWindowBar", [0.07, 1.3, 0.07], [-4.6, KERB + 1.75, FRONT - 0.13], m["white"], bevel=0.006)
    s.rod("Downpipe", 0.1, high - 0.3, [HOUSE_END - 0.35, high / 2, FRONT + 0.1], m["zinc"])
    for column, x in enumerate(columns):
        for row, y in enumerate(floors):
            window(s, m, x, y, night and (column * 2 + row) % 3 == 1)


def shop(s, m, night):
    z = FRONT
    for x in (-1.8, -0.6, 0.6, 1.8):
        s.box("ShopPost", [0.08, 2.3, 0.1], [x, KERB + 1.45, z - 0.06], m["frame"], bevel=0.008)
    for y in (KERB + 0.34, KERB + 2.56):
        s.box("ShopRail", [3.68, 0.1, 0.12], [0, y, z - 0.06], m["frame"], bevel=0.008)
    s.box("ShopPane", [3.6, 2.2, 0.012], [0, KERB + 1.45, z - 0.07], m["glass"])
    s.box("ShopSign", [4.2, 0.42, 0.08], [0, KERB + 2.86, z + 0.05], m["frame"], bevel=0.012)
    s.box("Door", [1.02, 2.24, 0.05], [2.9, KERB + 1.12, z - 0.1], m["frame"], bevel=0.008)
    s.box("DoorPane", [0.74, 1.5, 0.06], [2.9, KERB + 1.35, z - 0.1], m["dark_glass"])
    s.rod("DoorHandle", 0.03, 0.4, [2.52, KERB + 1.1, z - 0.03], m["zinc"])
    s.box("Awning", [4.3, 0.03, 1.15], [0, KERB + 2.72, z + 0.6], m["awning"], lean=17)
    s.box("AwningEdge", [4.3, 0.2, 0.02], [0, KERB + 2.46, z + 1.15], m["awning"])
    s.box("ShopFloor", [5, 0.1, 4], [0, KERB, z - 2.35], m["shop_floor"])
    s.box("ShopBack", [5, 3, 0.1], [0, 1.6, z - 4.3], m["shop_wall"])
    s.box("ShopCeiling", [5, 0.1, 4], [0, KERB + 2.9, z - 2.35], m["white"])
    for x in (-2.5, 2.2):
        s.box("ShopSide", [0.1, 3, 4], [x, 1.6, z - 2.35], m["shop_wall"])
    goods = ("goods_a", "goods_b", "goods_c", "wood")
    for level in range(4):
        s.box("Shelf", [4.2, 0.04, 0.4], [-0.1, 0.55 + level * 0.55, z - 4.0], m["wood"])
        for i in range(13):
            tall = 0.2 + 0.05 * ((i * 5 + level) % 4)
            s.box("Goods", [0.2, tall, 0.2], [-2.0 + i * 0.31, 0.57 + level * 0.55 + tall / 2, z - 3.95],
                  m[goods[(i * 3 + level) % 4]], bevel=0.01)
    s.box("Display", [3.2, 0.5, 0.6], [0, KERB + 0.3, z - 0.6], m["wood"], bevel=0.01)
    for i in range(7):
        s.rod("Ware", 0.16 + 0.03 * (i % 3), 0.24 + 0.06 * (i % 2), [-1.35 + i * 0.45, KERB + 0.69, z - 0.6],
              m[goods[i % 3]], segments=20)
    for x in (-1.2, 1.2):
        s.rod("ShopLampShade", 0.3, 0.16, [x, KERB + 2.3, z - 1.6], m["lamp_lit" if night else "white"], segments=24)
        if night:
            s.lamp("ShopLamp", "point", [x, KERB + 2.1, z - 1.6], SHOP_LAMP, 3.4, 7, {"light.bake": 1})


def neighbour(s, m, night):
    """The house across the side street and the one that joins ours."""
    s.box("Neighbour", [8, 8.2, 9], [17.2, 4.1, FRONT - 4.6], m["neighbour"])
    s.box("NeighbourCornice", [8.3, 0.22, 9.3], [17.2, 8.2, FRONT - 4.6], m["stone"], bevel=0.03)
    for y in (2.0, 4.8, 7.0):
        for i, x in enumerate((14.4, 16.4, 18.4)):
            lit = night and (i + int(y)) % 3 == 0
            s.box("NeighbourWindow", [1.0, 1.4, 0.06], [x, y, FRONT - 0.1], m["room_lit" if lit else "dark_glass"])
            s.box("NeighbourSill", [1.2, 0.06, 0.16], [x, y - 0.74, FRONT - 0.04], m["stone"], bevel=0.006)
        for i, z in enumerate((-4.4, -6.8, -9.2)):
            lit = night and (i + int(y)) % 4 == 1
            s.box("NeighbourWindow", [0.06, 1.4, 1.0], [13.2, y, z], m["room_lit" if lit else "dark_glass"])
            s.box("NeighbourSill", [0.16, 0.06, 1.2], [13.14, y - 0.74, z], m["stone"], bevel=0.006)
    s.box("NextHouse", [12, 11.4, 9], [-15.05, 5.7, FRONT - 4.7], m["neighbour"])
    for y in (2.0, 5.0, 8.0):
        for x in (-10.6, -13.2, -15.8):
            s.box("NextWindow", [1.1, 1.6, 0.06], [x, y, FRONT - 0.2], m["dark_glass"])


def furniture(s, m, night):
    for x, z, reach in ((4.9, -0.45, 1), (-9.4, -0.45, 1)):
        s.rod("LampFoot", 0.2, 0.5, [x, KERB + 0.25, z], m["iron"])
        s.rod("LampPole", 0.1, 5.2, [x, KERB + 2.6, z], m["iron"])
        s.rod("LampArm", 0.06, 1.1, [x, KERB + 5.15, z + 0.5 * reach], m["iron"], rotation=(90, 0, 0))
        s.box("LampHead", [0.26, 0.1, 0.62], [x, KERB + 5.1, z + 1.15], m["iron"], bevel=0.03)
        s.box("LampGlass", [0.2, 0.03, 0.5], [x, KERB + 5.035, z + 1.15], m["lamp_lit" if night else "white"])
        if night:
            s.lamp("StreetLamp", "spot", [x, KERB + 4.98, z + 1.15], STREET_LAMP, 26, 16, {"light.cone": 68},
                   look_at=[x, 0, z + 1.151])
    s.rod("Bin", 0.42, 0.8, [3.6, KERB + 0.42, -0.55], m["bin"], segments=28)
    s.rod("BinLid", 0.46, 0.06, [3.6, KERB + 0.85, -0.55], m["iron"], segments=28)
    for i in range(3):
        s.rod("Bollard", 0.12, 0.85, [5.9, KERB + 0.42, -1.2 - i * 1.4], m["iron"])
    s.rod("SignPole", 0.06, 2.7, [5.75, KERB + 1.35, -0.4], m["zinc"])
    s.rod("Sign", 0.6, 0.02, [5.75, KERB + 2.45, -0.36], m["sign_blue"], rotation=(90, 0, 0), segments=40)
    for x in (-2.15, 2.1):
        s.box("Planter", [0.42, 0.42, 0.42], [x, KERB + 0.21, FRONT + 0.36], m["base"], bevel=0.02)
        for i in range(34):
            turn, lean = i * 137.5, 12 + (i * 23) % 48
            s.box("Leaf", [0.05, 0.42 + 0.05 * (i % 4), 0.004], [x, KERB + 0.62, FRONT + 0.36], m["leaf"],
                  turn=turn, lean=lean, props={"renderer.bake": 2})


def night_lights(s):
    """Headlights of the car, and a neon tube around the shop sign."""
    for z in (0.61, 1.69):
        s.lamp("Headlight", "spot", [0.3, 0.535, z], HEADLIGHT, 5, 16, {"light.cone": 40}, look_at=[9, -0.3, z])
    # A tube is too thin for the baker's rays to find: lamps on it light the wall.
    tube, y, z = dict(material=glowing("neon", NEON, 9), props={"renderer.bake": 3}), KERB + 2.86, FRONT + 0.11
    for dy in (-0.17, 0.17):
        s.rod("Neon", 0.03, 4.0, [0, y + dy, z], rotation=(0, 0, 90), segments=10, **tube)
    for dx in (-2.0, 2.0):
        s.rod("Neon", 0.03, 0.34, [dx, y, z], segments=10, **tube)
    for x in (-1.6, -0.8, 0, 0.8, 1.6):
        s.lamp("NeonLight", "point", [x, y + 0.17, z + 0.02], NEON, 0.35, 5, {"light.bake": 1})


def build(s, engine, night):
    m_ = materials()
    m_.update(room_dark=m("room_dark", [0.03, 0.03, 0.03], 0.9), room_lit=glowing("room_lit", [0.9, 0.62, 0.34], 1.2),
              lamp_lit=glowing("lamp_lit", [1.0, 0.8, 0.55], 11))
    ground(s, m_)
    for part in (house, shop, neighbour, furniture):
        part(s, m_, night)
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
    s.surroundings("sky_picture=library/polyhaven/potsdamer_platz/potsdamer_platz.hdr sky_brightness=0.1 "
                   "exposure=1.0 fog=0.006 fog_color=0.012,0.013,0.018 ground_fog=0.02 ground_fog_height=1.2 wet=1 rain=0.6")

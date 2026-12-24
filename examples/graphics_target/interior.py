"""A furnished living room, late afternoon: low sun through one window, a floor
lamp and a small table lamp already on. 5.2 x 4.4 x 2.6 m, origin on the floor
in the middle, the window in the -x wall."""
from stage import write_material

SCENE = "scenes/interior.daidalos"
LAMPLIGHT = [1.0, 0.72, 0.44]
CAMERAS = {
    "Overview": ([2.25, 1.45, 1.95], [-1.6, 0.85, -1.2]),
    "Window": ([1.6, 1.3, -1.75], [-2.6, 1.05, 0.55]),
    "Mirror": ([-0.75, 1.4, 0.95], [2.5, 1.3, -0.6]),
}


def materials():
    m = write_material
    return {
        "plaster": m("plaster", [0.74, 0.70, 0.63], 0.92),
        "accent": m("accent", [0.17, 0.27, 0.26], 0.9),
        "ceiling": m("ceiling", [0.84, 0.83, 0.80], 0.95),
        "parquet": m("parquet", [0.36, 0.21, 0.115], 0.38),
        "white": m("white", [0.80, 0.79, 0.76], 0.42),
        "walnut": m("walnut", [0.19, 0.10, 0.055], 0.36),
        "oak": m("oak", [0.46, 0.30, 0.16], 0.45),
        "linen": m("linen", [0.55, 0.51, 0.44], 0.95),
        "velvet": m("velvet", [0.11, 0.21, 0.23], 0.8),
        "rust": m("rust", [0.52, 0.19, 0.08], 0.9),
        "ochre": m("ochre", [0.62, 0.40, 0.11], 0.9),
        "wool": m("wool", [0.60, 0.55, 0.47], 1.0),
        "wool_dark": m("wool_dark", [0.24, 0.17, 0.14], 1.0),
        "brass": m("brass", [0.83, 0.60, 0.29], 0.24, metallic=1),
        "steel": m("steel", [0.62, 0.62, 0.62], 0.2, metallic=1),
        "black": m("black", [0.02, 0.02, 0.022], 0.35),
        "glass": m("glass", [0.9, 0.95, 0.93], 0.03, transparency=0.96),
        "mirror": m("mirror", [0.92, 0.93, 0.93], 0.03, metallic=1),
        "ceramic": m("ceramic", [0.78, 0.76, 0.71], 0.16),
        "terracotta": m("terracotta", [0.50, 0.23, 0.13], 0.8),
        "leaf": m("leaf", [0.055, 0.15, 0.045], 0.5),
        "paper": m("paper", [0.72, 0.68, 0.58], 0.9),
        "shade": m("shade", [0.90, 0.78, 0.58], 0.9, emissive=0.8),
        "print_a": m("print_a", [0.42, 0.20, 0.13], 0.6),
        "print_b": m("print_b", [0.13, 0.22, 0.30], 0.6),
    }


def shell(s, m):
    s.box("Floor", [5.6, 0.2, 4.8], [0, -0.1, 0], m["parquet"])
    s.box("Ceiling", [5.6, 0.2, 4.8], [0, 2.7, 0], m["ceiling"])
    s.box("WallBack", [5.6, 2.6, 0.2], [0, 1.3, -2.3], m["accent"])
    s.box("WallFront", [5.6, 2.6, 0.2], [0, 1.3, 2.3], m["plaster"])
    s.box("WallRight", [0.2, 2.6, 4.4], [2.7, 1.3, 0], m["plaster"])
    s.wall_with_opening("WallWindow", [0.2, 2.6, 4.4], [-2.7, 1.3, 0], m["plaster"],
                        opening=[0.4, 1.45, 1.8], opening_at=[0, 0.225, 0])
    for z in (-2.19, 2.19):
        s.box("Skirting", [5.2, 0.09, 0.02], [0, 0.045, z], m["white"], bevel=0.004)
    for x in (-2.59, 2.59):
        s.box("Skirting", [0.02, 0.09, 4.36], [x, 0.045, 0], m["white"], bevel=0.004)


def window(s, m):
    s.box("Sill", [0.34, 0.035, 2.0], [-2.63, 0.79, 0], m["white"], bevel=0.008)
    for z in (-0.87, 0, 0.87):
        s.box("Mullion", [0.06, 1.45, 0.06], [-2.72, 1.525, z], m["white"], bevel=0.006)
    for y in (0.83, 2.22):
        s.box("Rail", [0.06, 0.06, 1.8], [-2.72, y, 0], m["white"], bevel=0.006)
    s.box("Pane", [0.008, 1.36, 1.72], [-2.72, 1.525, 0], m["glass"])
    s.rod("CurtainRod", 0.025, 2.9, [-2.5, 2.42, 0], m["brass"], rotation=(90, 0, 0))
    for side in (-1, 1):                    # folds: rods that overlap
        for i in range(9):
            s.rod("Curtain", 0.085, 2.36, [-2.5 + 0.025 * (i % 2), 1.22, side * (0.95 + i * 0.055)],
                  m["linen"], segments=12)
    s.box("Radiator", [0.09, 0.5, 1.2], [-2.53, 0.38, 0], m["white"], bevel=0.02)
    for i in range(12):
        s.box("Fin", [0.03, 0.46, 0.05], [-2.475, 0.38, -0.55 + i * 0.1], m["white"], bevel=0.008)


def sofa(s, m):
    x, z = -0.35, -1.62
    s.box("SofaBase", [2.1, 0.2, 0.86], [x, 0.24, z], m["velvet"], bevel=0.04)
    s.box("SofaBack", [2.1, 0.52, 0.22], [x, 0.58, z - 0.34], m["velvet"], bevel=0.06, soft=True)
    for side in (-1, 1):
        s.box("SofaArm", [0.2, 0.42, 0.88], [x + side * 1.02, 0.42, z], m["velvet"], bevel=0.06, soft=True)
        s.box("SofaSeat", [0.92, 0.17, 0.66], [x + side * 0.465, 0.42, z + 0.09], m["velvet"], bevel=0.05, soft=True)
        for dz in (-0.34, 0.34):
            s.rod("SofaFoot", 0.035, 0.14, [x + side * 0.94, 0.07, z + dz], m["walnut"])
    s.box("Cushion", [0.44, 0.42, 0.14], [x - 0.68, 0.68, z - 0.12], m["rust"], bevel=0.05, soft=True, turn=14)
    s.box("Cushion", [0.40, 0.38, 0.13], [x + 0.66, 0.66, z - 0.12], m["ochre"], bevel=0.05, soft=True, turn=-18)


def armchair(s, m):
    x, z, turn = 1.55, -0.55, -62
    s.box("ChairSeat", [0.66, 0.16, 0.64], [x, 0.38, z], m["linen"], bevel=0.05, soft=True, turn=turn)
    s.box("ChairBack", [0.66, 0.56, 0.15], [x + 0.25, 0.68, z - 0.13], m["linen"], bevel=0.05, soft=True, turn=turn)
    for dx, dz in ((-0.32, 0.1), (0.08, 0.36), (0.3, -0.32), (-0.1, -0.36)):
        s.rod("ChairLeg", 0.03, 0.32, [x + dx * 0.8, 0.16, z + dz * 0.8], m["walnut"])


def table(s, m):
    x, z = -0.3, -0.35
    s.box("Rug", [2.7, 0.014, 1.9], [x, 0.007, z], m["wool"], bevel=0.004)
    for dz in (-0.78, 0.78):
        s.box("RugStripe", [2.7, 0.004, 0.07], [x, 0.016, z + dz], m["wool_dark"])
    s.rod("TableTop", 0.86, 0.035, [x, 0.4, z], m["walnut"], segments=48)
    for dx, dz in ((0.25, 0.1), (-0.21, 0.17), (-0.04, -0.27)):
        s.rod("TableLeg", 0.035, 0.38, [x + dx, 0.2, z + dz], m["brass"])
    s.rod("Bowl", 0.24, 0.07, [x + 0.13, 0.455, z - 0.08], m["ceramic"], segments=32)
    s.box("Book", [0.21, 0.028, 0.28], [x - 0.17, 0.432, z + 0.1], m["print_b"], bevel=0.003, turn=24)
    s.box("Book", [0.18, 0.022, 0.25], [x - 0.165, 0.457, z + 0.1], m["paper"], bevel=0.003, turn=11)
    s.rod("Mug", 0.075, 0.09, [x + 0.2, 0.463, z + 0.2], m["terracotta"], segments=28)


def shelf(s, m):
    x, z, wide, high = 1.55, -2.03, 1.5, 2.0
    for side in (-1, 1):
        s.box("ShelfSide", [0.03, high, 0.3], [x + side * wide / 2, high / 2, z], m["oak"], bevel=0.003)
    levels = [0.08, 0.5, 0.92, 1.34, 1.76]
    for y in levels + [high]:
        s.box("ShelfBoard", [wide, 0.03, 0.3], [x, y, z], m["oak"], bevel=0.003)
    covers = ["print_a", "paper", "print_b", "accent", "walnut", "ochre", "linen", "rust"]
    for row, y in enumerate(levels[:4]):
        at = x - wide / 2 + 0.05
        for i in range(17):
            thick, tall = 0.024 + 0.011 * ((i * 7 + row * 3) % 4), 0.2 + 0.024 * ((i * 5 + row) % 5)
            if (i + row * 5) % 13 == 6:     # a gap now and then
                at += 0.13
                continue
            s.box("Book", [thick, tall, 0.19], [at + thick / 2, y + 0.015 + tall / 2, z + 0.02],
                  m[covers[(i * 3 + row) % len(covers)]], bevel=0.002)
            at += thick + 0.002
    s.rod("Vase", 0.13, 0.17, [x + 0.45, 1.86, z], m["ceramic"], segments=32)
    s.box("Box", [0.3, 0.14, 0.2], [x - 0.35, 1.845, z], m["wool_dark"], bevel=0.006)


def sideboard(s, m):
    """Along the +x wall, the mirror above it."""
    x, z = 2.38, 0.75
    s.box("Sideboard", [0.4, 0.5, 1.5], [x, 0.4, z], m["walnut"], bevel=0.006)
    for side in (-1, 1):
        s.box("SideboardDoor", [0.012, 0.44, 0.72], [x - 0.205, 0.4, z + side * 0.368], m["oak"], bevel=0.003)
        s.rod("Knob", 0.022, 0.02, [x - 0.22, 0.42, z + side * 0.05], m["brass"], rotation=(0, 0, 90))
        for dx in (-0.15, 0.15):
            s.rod("SideboardFoot", 0.028, 0.15, [x + dx, 0.075, z + side * 0.68], m["brass"])
    s.rod("MirrorFrame", 0.92, 0.035, [2.58, 1.45, z], m["brass"], rotation=(0, 0, 90), segments=64)
    s.rod("Mirror", 0.87, 0.012, [2.562, 1.45, z], m["mirror"], rotation=(0, 0, 90), segments=64)
    s.rod("LampFoot", 0.13, 0.02, [x, 0.66, z + 0.5], m["brass"], segments=32)
    s.rod("LampStem", 0.02, 0.26, [x, 0.79, z + 0.5], m["brass"])
    s.rod("LampShade", 0.24, 0.18, [x, 0.99, z + 0.5], m["shade"], segments=40,
          props={"renderer.bake": 2})
    s.lamp("TableLamp", "point", [x - 0.16, 0.95, z + 0.5], LAMPLIGHT, 0.5, 5, {"light.bake": 1})
    s.box("Tray", [0.2, 0.015, 0.3], [x, 0.658, z - 0.35], m["steel"], bevel=0.003)
    s.rod("Bottle", 0.06, 0.2, [x + 0.03, 0.765, z - 0.4], m["ceramic"], segments=28)


def floor_lamp(s, m):
    x, z = -1.95, -1.75
    s.rod("FloorLampFoot", 0.28, 0.025, [x, 0.0125, z], m["black"], segments=40)
    s.rod("FloorLampStem", 0.022, 1.5, [x, 0.77, z], m["brass"])
    s.rod("FloorLampShade", 0.38, 0.27, [x, 1.6, z], m["shade"], segments=48, props={"renderer.bake": 2})
    s.lamp("FloorLampUp", "spot", [x, 1.72, z], LAMPLIGHT, 2.2, 5, {"light.cone": 62, "light.bake": 1},
           look_at=[x, 2.6, z + 0.001])
    s.lamp("FloorLampDown", "spot", [x, 1.48, z], LAMPLIGHT, 2.6, 5, {"light.cone": 58, "light.bake": 1},
           look_at=[x, 0, z + 0.001])


def details(s, m):
    for i, (print_name, wide, high) in enumerate((("print_b", 0.5, 0.68), ("print_a", 0.42, 0.42))):
        x = -0.75 + i * 0.68
        s.box("Frame", [wide, high, 0.025], [x, 1.55, -2.185], m["black"], bevel=0.004)
        s.box("Mount", [wide - 0.03, high - 0.03, 0.004], [x, 1.55, -2.171], m["paper"])
        s.box("Print", [wide - 0.16, high - 0.17, 0.003], [x, 1.55, -2.168], m[print_name])
    x, z = -2.0, 1.55
    s.rod("Pot", 0.34, 0.3, [x, 0.15, z], m["terracotta"], segments=40)
    for i in range(26):                     # a plant of leaning blades
        turn, lean = i * 137.5, 14 + (i * 17) % 34
        s.box("Leaf", [0.045, 0.62 + 0.05 * (i % 5), 0.004], [x, 0.58, z], m["leaf"], props={"renderer.bake": 2},
              turn=turn, lean=lean)


def build(s):
    m = materials()
    for part in (shell, window, sofa, armchair, table, shelf, sideboard, floor_lamp, details):
        part(s, m)
    s.lamp("Sun", "sun", [0, 0, 0], [1.0, 0.78, 0.55], 9.0, 1, look_at=[-3.4, 2.05, 0.75])
    s.surroundings("sky=0.42,0.58,0.86 ground=0.30,0.27,0.22 ambient=1.6 exposure=1.05 "
                   "shadow_extent=9 fog=0 fog_color=0.78,0.74,0.68")
    s.reflections("RoomReflections", [0, 1.3, 0], [5.2, 2.6, 4.4])
    for name, (eye, target) in CAMERAS.items():
        s.camera(name, eye, target)

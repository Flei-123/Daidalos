"""A cut open rig tower with three floors and 60 lamps on one power grid: the
generator fails and the floors go dark one after the other, the red emergency
lamps stay. Built through the agent commands, `dai` is anything with ok(cmd, ...)."""
import os

FLOORS = 3
FLOOR_HEIGHT = 3.0
ROWS, COLUMNS = 4, 5
FAILS_AT = 60           # tick at which the generator stops
LAMP_WATTS = 20

DIRECTOR = """function frame() {
    if (__game("tick", "") === %d) kit.power.set(scene.find("Generator"), false);
}
""" % FAILS_AT

MATERIALS = {
    "cover.daimat": "daidalos-material 1\ncolor 0.9 0.9 0.85\nemissive 1.6 1.45 1.1\n",
    "exit.daimat": "daidalos-material 1\ncolor 0.4 0.05 0.03\nemissive 1.4 0.08 0.03\n",
}


def floor_delay(floor):
    """The top floor loses power first."""
    return 0.5 + (FLOORS - 1 - floor) * 1.0


def build(dai, project):
    dai.ok("project.create", path=project)
    materials = os.path.join(project, "assets", "materials")
    os.makedirs(materials, exist_ok=True)
    for name, text in MATERIALS.items():
        with open(os.path.join(materials, name), "w") as f:
            f.write(text)

    def add(name, **more):
        dai.ok("scene.add", project=project, name=name, **more)

    def box(name, size, position, color, **more):
        add(name, size=size, position=position, color=color, motion="static", **more)

    add("World", kind="empty", props={"environment": "sky=0,0,0 ground=0,0,0 ambient=0 fog=0 exposure=0.7"})
    add("Generator", kind="empty", props={"power.supply": 2000})
    for floor in range(FLOORS):
        base = floor * FLOOR_HEIGHT
        add("Fuse %d" % floor, kind="empty",
            props={"power.from": "Generator", "power.fuse": 600, "power.delay": floor_delay(floor)})
        box("Slab %d" % floor, [10, 0.2, 6], [0, base - 0.1, 0], [0.45, 0.46, 0.48])
        box("Back %d" % floor, [10, FLOOR_HEIGHT - 0.2, 0.2], [0, base + 1.4, -3], [0.7, 0.68, 0.62])
        for side, x in (("Left", -5), ("Right", 5)):
            box("%s %d" % (side, floor), [0.2, FLOOR_HEIGHT - 0.2, 6], [x, base + 1.4, 0], [0.5, 0.56, 0.6])
        box("Crate %d" % floor, [1, 1, 1], [-3.2 + floor * 2.6, base + 0.5, -1.2], [0.5, 0.32, 0.12])
        add_lamps(add, box, floor, base)
        add_exit_lamp(add, floor, base)
    box("Roof", [10, 0.2, 6], [0, FLOORS * FLOOR_HEIGHT - 0.1, 0], [0.45, 0.46, 0.48])
    add("Camera", kind="camera", position=[0, 4.4, 14], look_at=[0, 4.4, 0])
    add("Director", kind="empty")
    dai.ok("script.write", project=project, path="director.js", source=DIRECTOR, attach="Director")


def add_lamps(add, box, floor, base):
    for row in range(ROWS):
        for column in range(COLUMNS):
            name = "Lamp %d %d %d" % (floor, row, column)
            at = [-4 + column * 2.0, base + 2.6, -2.2 + row * 1.4]
            add(name, kind="light", position=at, intensity=0.35, range=4,
                props={"power.from": "Fuse %d" % floor, "power.load": LAMP_WATTS, "power.start": 1.0})
            add("Cover %d %d %d" % (floor, row, column), parent=name, size=[0.5, 0.06, 0.2], position=[0, 0.1, 0],
                props={"material": "materials/cover.daimat", "rigidbody.enabled": False, "renderer.bake": 3})


def add_exit_lamp(add, floor, base):
    name = "Exit %d" % floor
    add(name, kind="light", position=[4.6, base + 2.2, -1.0], intensity=0.8, range=6,
        props={"light.color": [1, 0.08, 0.03], "power.from": "Fuse %d" % floor, "power.battery": 120,
               "power.emergency": 1})
    add("Sign %d" % floor, parent=name, size=[0.1, 0.25, 0.5], position=[0.25, 0, 0],
        props={"material": "materials/exit.daimat", "rigidbody.enabled": False, "renderer.bake": 3})

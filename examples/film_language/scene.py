"""A yard and a room with two figures, the sets of the films written in film
language only (no coordinates in them). `dai` is anything with ok(cmd, ...).

    DAI=$PWD/build/dai python3 examples/film_language/scene.py <new folder>
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = os.path.join(HERE, "..", "models")

FIGURES = ["explorer", "park/tilly"]
YARD_PROPS = ["park_kit/bus_shelter", "park_kit/cafe_set", "street/planter", "street/litter_bin"]
ROOM_PROPS = ["room/sofa", "room/coffee_table", "room/floor_lamp", "room/bookshelf", "room/houseplant", "room/rug"]

DAY = "sky=0.45,0.6,0.85 ground=0.22,0.2,0.16 ambient=0.7 exposure=0.55"
EVENING = "sky=0.05,0.06,0.1 ground=0.03,0.025,0.02 ambient=0.5 exposure=0.7"

FILMS = ["yard.film", "room.film"]
YARD, ROOM = "scenes/yard.daidalos", "scenes/room.daidalos"


def stem(recipe):
    return recipe.rsplit("/", 1)[-1]


def build(dai, project):
    dai.ok("project.create", path=project)
    models = os.path.join(project, "models")
    os.makedirs(models, exist_ok=True)
    for recipe in FIGURES + YARD_PROPS + ROOM_PROPS:
        dai.ok("model.build", recipe=os.path.abspath(os.path.join(MODELS, recipe + ".json")),
               out=os.path.join(models, stem(recipe) + ".glb"))
    build_yard(dai, project)
    build_room(dai, project)
    for film in FILMS:
        with open(os.path.join(HERE, film)) as source, open(os.path.join(project, film), "w") as target:
            target.write(source.read())


class Set:
    def __init__(self, dai, project, scene):
        self.dai, self.where = dai, {"project": project, "scene": scene}
        dai.ok("scene.create", **self.where)

    def add(self, name, **more):
        self.dai.ok("scene.add", name=name, **self.where, **more)

    def box(self, name, size, position, color):
        self.add(name, size=size, position=position, color=color, motion="static")

    def model(self, name, recipe, position, turn=0, **props):
        self.add(name, position=position, rotation=[0, turn, 0], motion="none",
                 props=dict({"node.asset": "models/%s.glb" % stem(recipe)}, **props))

    def surroundings(self, text):
        self.add("Surroundings", kind="empty", props={"environment": text, "renderer.enabled": 0})


def build_yard(dai, project):
    yard = Set(dai, project, YARD)
    yard.box("Ground", [60, 1, 60], [0, -0.5, 0], [0.2, 0.26, 0.12])
    yard.box("Path", [3, 0.04, 30], [0, 0.0, 0], [0.42, 0.37, 0.3])
    yard.box("Wall back", [18, 1.4, 0.4], [0, 0.7, -8], [0.45, 0.25, 0.18])
    yard.box("Wall side", [0.4, 1.4, 12], [-9, 0.7, -2], [0.45, 0.25, 0.18])
    yard.box("House", [7, 5, 3], [6, 2.5, -11], [0.7, 0.62, 0.5])
    yard.box("Roof", [7.6, 0.4, 3.6], [6, 5.2, -11], [0.3, 0.12, 0.1])
    yard.model("Shelter", "park_kit/bus_shelter", [-4, 0, -4.5])
    yard.model("Cafe", "park_kit/cafe_set", [3.4, 0, -2.5], -30)
    for i, (x, z) in enumerate(((-2.2, -6.5), (2.2, -6.5), (-2.4, 3.5), (5.5, 1.5))):
        yard.model("Planter %d" % i, "street/planter", [x, 0, z])
    yard.model("Bin", "street/litter_bin", [-2.1, 0, -1.8])
    yard.model("Nora", "explorer", [0, 0, 0], 0, anim="idle")
    yard.model("Tilly", "park/tilly", [1.3, 0, 0.3], -70, anim="curious")
    yard.add("Sun", kind="light", light="sun", position=[8, 10, 6], rotation=[-38, 40, 0], intensity=2.2)
    yard.surroundings(DAY)


def build_room(dai, project):
    room = Set(dai, project, ROOM)
    room.box("Floor", [8, 0.2, 7], [0, -0.1, 0], [0.28, 0.17, 0.09])
    room.box("Back wall", [8, 3.2, 0.2], [0, 1.6, -3.5], [0.42, 0.45, 0.4])
    room.box("Left wall", [0.2, 3.2, 7], [-4, 1.6, 0], [0.42, 0.45, 0.4])
    room.box("Right wall", [0.2, 3.2, 7], [4, 1.6, 0], [0.42, 0.45, 0.4])
    room.model("Rug", "room/rug", [0, 0, -0.3])
    room.model("Sofa", "room/sofa", [-0.6, 0, -2.7])
    room.model("Table", "room/coffee_table", [-0.4, 0, -1.4])
    room.model("Floor lamp", "room/floor_lamp", [1.9, 0, -2.8])
    room.model("Books", "room/bookshelf", [-3.6, 0, -1.6], 90)
    room.model("Plant", "room/houseplant", [3.3, 0, -2.9])
    room.model("Anna", "explorer", [-0.75, 0, 0], 90, anim="idle")
    room.model("Ben", "park/tilly", [0.55, 0, 0], -90, anim="idle")
    room.add("Glow", kind="light", light="point", position=[1.9, 1.5, -2.6], intensity=5, range=6,
             props={"light.color": [1.0, 0.7, 0.4]})
    room.add("Window", kind="light", light="area", position=[-3.8, 1.8, 0.8], rotation=[0, 90, 0], intensity=3,
             range=8, props={"light.color": [0.65, 0.75, 1.0]})
    room.surroundings(EVENING)


if __name__ == "__main__":
    sys.path.insert(0, os.path.join(HERE, "..", "..", "tests"))
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    build(session, os.path.abspath(sys.argv[1]))
    session.close()

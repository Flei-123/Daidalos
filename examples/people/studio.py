"""A photo studio with one person in it: a dark room, a soft lamp from the side, a weak
one opposite, one from behind on the hair. Builds the recipes beside this file and
writes a film with a portrait and a whole view of each (one picture per shot); talk.film
is eight seconds of the nurse.

    DAI=$PWD/build/dai python3 examples/people/studio.py <new folder> [names]
    build/dai film.render project=<folder> film=film/portraits.film out=<pictures> samples=16
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
EYES = {"worker": 1.68, "nurse": 1.56, "granny": 1.46, "student": 1.62, "boss": 1.64, "soldier": 1.63, "diver": 1.62,
        "ghoul": 1.8, "faun": 1.95}       # metres above the floor
WALL, WARM, COOL = [0.09, 0.095, 0.105], [1, 0.95, 0.88], [0.82, 0.9, 1]


def lamp(dai, project, name, size, position, target, strength, color):
    dai.ok("scene.add", project=project, name=name, kind="light", light="area", size=size, position=position,
           look_at=target, intensity=strength, props={"light.color": color, "light.shadow": 1})


def connect():
    """The engine's CLI as one session (DAI = the binary)."""
    sys.path.insert(0, os.path.join(HERE, "..", "..", "tests"))
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    return test_agent.Dai()


def build(dai, project, recipes):
    """recipes: name -> recipe file or recipe."""
    dai.ok("project.create", path=project)
    for name, recipe in recipes.items():
        dai.ok("model.build", recipe=recipe, out=os.path.join(project, "assets", name + ".glb"))
    names = list(recipes)
    for name, size, position in (("Floor", [14, 0.2, 14], [0, -0.1, 0]), ("Wall", [14, 7, 0.2], [0, 3.5, -4])):
        dai.ok("scene.add", project=project, name=name, size=size, position=position, color=WALL, motion="static")
    dai.ok("scene.add", project=project, name="Person", position=[0, 0, 0], motion="static",
           props={"node.asset": names[0] + ".glb", "face.look": "camera"})
    lamp(dai, project, "Key", [1.1, 1.4, 0], [-1.7, 2.3, 1.9], [0, 1.4, 0], 9, WARM)
    lamp(dai, project, "Fill", [1.6, 2, 0], [2.6, 1.6, 2.2], [0, 1.3, 0], 2.2, COOL)
    lamp(dai, project, "Rim", [0.5, 1.6, 0], [1.3, 2.5, -1.9], [0, 1.5, 0], 9, COOL)
    dai.ok("scene.add", project=project, name="Lens", kind="camera", position=[0, 1.6, 1.4], look_at=[0, 1.6, 0], tag="MainCamera")
    os.makedirs(os.path.join(project, "film"), exist_ok=True)
    with open(os.path.join(HERE, "talk.film")) as source, open(os.path.join(project, "film", "talk.film"), "w") as target:
        target.write(source.read())


def portraits(names):
    lines = ["size 3840x2160", "fps 1", "scene scenes/main.daidalos", "Person.anim stand", "Person.face.look Lens"]
    for i, name in enumerate(names):
        eyes = EYES[name]
        for shot, eye, target, lens in (("face", [0.3, eyes, 1.75], [0, eyes - 0.05, 0], 85), ("whole", [0.7, 1.1, 4.2], [0, eyes * 0.54, 0], 45)):
            lines += ["", "shot %s_%s - +1 subject=Person" % (name, shot), "  Person.node.asset %s.glb" % name,
                      "  cam.eye %g,%g,%g" % tuple(eye), "  cam.target %g,%g,%g" % tuple(target), "  cam.lens %d" % lens]
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    session = connect()
    names = sys.argv[2:] or list(EYES)
    project = os.path.abspath(sys.argv[1])
    build(session, project, {n: os.path.join(HERE, n + ".json") for n in names})
    session.close()
    with open(os.path.join(project, "film", "portraits.film"), "w") as film:
        film.write(portraits(names))

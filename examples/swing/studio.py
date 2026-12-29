"""Builds the dancer and the dragon into a new project and copies swing.film beside them.

    DAI=$PWD/build/dai python3 examples/swing/studio.py <new folder>
    build/dai film.render project=<folder> film=film/swing.film out=swing.mp4
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def build(dai, project):
    dai.ok("project.create", path=project)
    for name, recipe in (("dancer", "dancer.json"), ("dragon", os.path.join("..", "models", "dragon.json"))):
        dai.ok("model.build", recipe=os.path.join(HERE, recipe), out=os.path.join(project, "assets", name + ".glb"))
    dai.ok("scene.add", project=project, name="Floor", size=[120, 0.2, 120], position=[20, -0.1, 0],
           color=[0.22, 0.23, 0.25], motion="static")
    for name, position in (("Dancer", [0, 0, 0]), ("Dragon", [40, 6, 0])):
        dai.ok("scene.add", project=project, name=name, position=position, motion="static",
               props={"node.asset": name.lower() + ".glb"})
    os.makedirs(os.path.join(project, "film"), exist_ok=True)
    shutil.copy(os.path.join(HERE, "swing.film"), os.path.join(project, "film", "swing.film"))


if __name__ == "__main__":
    sys.path.insert(0, os.path.join(HERE, "..", "..", "tests"))
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    build(session, os.path.abspath(sys.argv[1]))
    session.close()

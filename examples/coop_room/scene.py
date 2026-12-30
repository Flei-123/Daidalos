"""One room for two players on two machines (docs/NETWORK.md): one presses H and
reads out the code, the other presses J and types it. Both walk, the lever opens
the door for both. Built through the agent commands, `dai` is anything with
ok(cmd, ...)."""
import os

SCRIPTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "scripts")

# name, size, position, motion, colour
BLOCKS = [
    ("Floor", [20, 1, 16], [0, -0.5, 0], "static", [0.35, 0.4, 0.38]),
    ("WallBack", [20, 3, 0.4], [0, 1.5, -8], "static", [0.5, 0.45, 0.4]),
    ("WallLeft", [8.5, 3, 0.4], [-5.75, 1.5, -3], "static", [0.5, 0.45, 0.4]),
    ("WallRight", [8.5, 3, 0.4], [5.75, 1.5, -3], "static", [0.5, 0.45, 0.4]),
    ("Door", [3, 3, 0.3], [0, 1.5, -3], "kinematic", [0.6, 0.2, 0.2]),
    ("Lever", [0.3, 0.6, 0.3], [-3, 0.9, 1], "static", [0.2, 0.8, 0.2]),
    ("PlayerA", [0.6, 1, 0.6], [-1, 0.5, 4], "dynamic", [0.9, 0.3, 0.2]),
    ("PlayerB", [0.6, 1, 0.6], [1, 0.5, 5.5], "dynamic", [0.2, 0.4, 0.9]),
]

ATTACHED = [("player.js", "PlayerA"), ("player_b.js", "PlayerB"), ("lever.js", "Lever"),
            ("door.js", "Door"), ("lobby.js", "Camera")]


def build(dai, project):
    dai.ok("project.create", path=project)
    for name, size, position, motion, color in BLOCKS:
        dai.ok("scene.add", project=project, name=name, size=size, position=position,
               motion=motion, color=color)
    dai.ok("scene.add", project=project, name="Camera", kind="camera", position=[0, 9, 12],
           look_at=[0, 0, 0])
    for script, node in ATTACHED:
        # player_b.js is player.js with another slot: fields are per file.
        with open(os.path.join(SCRIPTS, script.replace("_b.js", ".js"))) as f:
            source = f.read()
        if script == "player_b.js":
            source = source.replace("let slot = 0;", "let slot = 1;")
        dai.ok("script.write", project=project, path=script, source=source, attach=node)

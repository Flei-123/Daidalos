"""The last picture: the televisions thrown out of the wreck lie around the camera and come on one
after the other, swinging round to the visitor; the nearest one asks the question last."""
from film import wall

# name, offset from LostTV (metres), degrees it has turned to, second of the shot it comes on, what it shows
SETS = (("Thrown0", (1.0, 0.0, -0.9), -24, 0.15, "Tilly"),       # two stacks behind, two sets cut by the frame in front
        ("Thrown1", (-0.98, 0.0, -0.95), 22, 0.35, "StarClose"),
        ("Thrown2", (1.04, 0.63, -1.0), -16, 0.55, "StarAside"),
        ("Thrown3", (-1.0, 0.63, -1.05), 14, 0.75, "Tilly"),
        ("Thrown4", (0.9, -0.1, 0.35), -34, 0.95, "StarClose"),
        ("Thrown5", (-0.88, -0.1, 0.4), 32, 1.15, "Tilly"))
LOST_ON = 1.35          # the one with the question
SWING = 70              # degrees a set still is turned away when its picture comes


def switch_times():
    """Seconds into the shot at which a set comes on, for the sound that goes with it."""
    return [at for _, _, _, at, _ in SETS] + [LOST_ON]


def add_sets(place, lost):
    wall.add_views(place)
    x, y, z = lost
    for name, (dx, dy, dz), turn, _, view in SETS:
        place.television(name, [x + dx, y + dy, z + dz], turn=turn, motion="kinematic")
        if view != "Tilly":
            place.order("scene.set", project=place.project, scene=place.scene, node=name, props={"screen.source": view})


def tracks():
    text = ""
    for name, _, turn, at, _ in SETS:
        away = turn + (SWING if turn < 0 else -SWING)
        text += ("  %sCase.transform.rotation 0:0,%d,0 %.2f:0,%d,0 %.2f:0,%d,0\n" % (name, away, at, away, at + 0.45, turn)
                 + "  %s.screen.brightness ease=hold 0:0 %.2f:1.8 %.2f:0.2 %.2f:1.5\n" % (name, at, at + 0.07, at + 0.14))
    return text + "  LostTV.screen.brightness ease=hold 0:0 %.2f:1.8 %.2f:0.3 %.2f:1.5\n" % (LOST_ON, LOST_ON + 0.08, LOST_ON + 0.16)


def shot(lost):
    """Low among them, creeping up on the last one."""
    x, y, z = lost
    eye = lambda back: "%.2f,%.2f,%.2f" % (x - back * 0.06, y + 0.36 + back * 0.12, z + back)
    look = lambda up: "%.2f,%.2f,%.2f" % (x + 0.02, y + up, z - 0.3)
    return ("  cam.eye %s %s\n  cam.target %s %s\n  cam.lens 36 34\n  cam.near 0.05\n  cam.shake 0.004\n"
            % (eye(3.0), eye(1.8), look(0.45), look(0.3)) + tracks())

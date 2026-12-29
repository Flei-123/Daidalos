"""The light of the pump room. What hangs there is on the power grid (docs/POWER.md): three fuses that go one after
the other, red lamps that come on when they are gone. The lamps of the film crew stand beside: big, soft, one per
face, all switched off; a shot of night_shift.film switches on its own."""
WARM, SKIN, COLD, MOON, RED = [1.0, 0.66, 0.36], [1.0, 0.88, 0.75], [0.55, 0.76, 1.0], [0.62, 0.78, 1.0], [1.0, 0.07, 0.03]
FUSES = ("FuseA", "FuseB", "FuseC")

# name, fuse, place of the socket, brightness, reach, shadows
HANGING = [("Lamp pump", "FuseB", [0.15, 2.68, 0.75], 1.5, 6, 1), ("Lamp riser", "FuseA", [-1.75, 2.68, -0.35], 1.7, 5, 1),
           ("Lamp bench", "FuseC", [2.7, 2.68, 0.7], 1.5, 5, 0), ("Lamp door", "FuseA", [-3.35, 2.45, 0.95], 0.7, 3.5, 0),
           ("Lamp locker", "FuseC", [1.4, 2.68, 1.7], 0.6, 3.5, 0)]
EMERGENCY = [("Red window", [3.42, 2.62, -0.05], 3.2), ("Red door", [-3.42, 2.62, 0.2], 3.2)]

# name, place, where it points, size, brightness, colour
CREW = [
    ("KeyMara", [0.30, 1.95, -1.30], [-0.85, 1.52, 0.05], [0.8, 0.7], 3.0, SKIN),
    ("RimMara", [-1.95, 2.35, 0.75], [-0.85, 1.45, 0.05], [0.3, 0.9], 2.4, COLD),
    ("KeyKarl", [-0.25, 1.72, -1.20], [0.65, 1.5, 0.05], [0.9, 0.6], 2.6, SKIN),
    ("RimKarl", [2.35, 2.2, -0.75], [0.95, 1.5, 0.05], [0.5, 0.8], 3.2, COLD),
    ("Night", [3.35, 1.85, -0.95], [-1.0, 1.1, 0.1], [1.1, 0.8], 2.6, MOON),
    ("RiserWarm", [-1.45, 2.05, 0.15], [-2.35, 1.5, -0.95], [0.25, 0.9], 1.9, WARM),
    ("RiserCold", [-3.2, 1.7, -1.75], [-2.35, 1.45, -0.95], [0.35, 1.5], 3.4, COLD),
]


def add_grid(stage):
    stage.add("Generator", kind="empty", props={"power.supply": 5000})
    for fuse in FUSES:
        stage.add(fuse, kind="empty", props={"power.from": "Generator", "power.fuse": 2000})
    for name, fuse, at, brightness, reach, shadow in HANGING:
        stage.add(name, kind="light", light="point", position=[at[0], at[1] - 0.2, at[2]], intensity=brightness, range=reach,
                  props={"light.color": WARM, "light.shadow": shadow, "power.from": fuse, "power.load": 60})
        stage.model(name + " cage", "cage_lamp", [0, 0.2, 0], 0, parent=name)
    for name, at, brightness in EMERGENCY:
        stage.add(name, kind="light", light="point", position=[at[0], at[1] - 0.2, at[2]], intensity=brightness, range=7,
                  props={"light.color": RED, "power.from": "Generator", "power.battery": 900, "power.emergency": 1})
        stage.model(name + " cage", "red_lamp", [0, 0.2, 0], 0, parent=name)
    stage.set("Switchboard", {"power.from": "FuseC", "power.load": 100})


def add_crew(stage):
    for name, at, target, size, brightness, color in CREW:
        stage.add(name, kind="light", light="area", position=at, look_at=target, size=[*size, 0], intensity=brightness, range=8,
                  props={"light.color": color, "light.enabled": 0, "light.reflected": 1 if name.startswith("Riser") else 0})


def add_night(stage):
    """What the window shows: clouds that a strike lights up. The rain is on its pane alone, none may fall in here."""
    stage.add("Sky", kind="sky", props={
        "sky.sunward": "0:0.020,0.028,0.040;0.3:0.012,0.018,0.030;1:0.005,0.008,0.015", "sky.toward": [1, 0.3, -0.2], "sky.clouds": 0.8, "sky.heaps": 0.4,
        "sky.cloudLow": [0.020, 0.026, 0.034], "sky.cloudHigh": [0.035, 0.044, 0.060], "sky.cloudDrift": [0.004, 0, 0.005]})
    stage.add("Weather", kind="storm", props={"storm.strength": 0.9, "storm.rain": 0, "storm.lightning": 0, "storm.fog": 0})
    stage.add("Bolt", kind="empty", position=[600, -1, -150])
    stage.behave("Bolt", "bolt.js")


def build(stage):
    add_grid(stage)
    add_crew(stage)
    add_night(stage)

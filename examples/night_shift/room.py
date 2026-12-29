"""The pump room as a scene: the shell, what stands in it, its marks and the two at work.

x runs from the door (-3.6) to the window (3.6), z from the switchboard (-2.4) to the locker (2.4).
Karl and Mara face each other along x over the pump; the riser stands behind her, the window behind him."""
import furniture
import marks
import room_light
import shell
from marks import BLACK, RED, WHITE, YELLOW, patch, sign, words

SCENE = "scenes/room.daidalos"
RISER = [-2.35, 0, -0.95]
PUMP = [0.2, 0, -0.17]
KARL, MARA = [0.70, 0, 0.05], [-0.85, 0, 0.05]
NORTH, SOUTH, WEST, EAST = -shell.DEPTH / 2, shell.DEPTH / 2, -shell.LENGTH / 2, shell.LENGTH / 2
BENCH = [EAST - 0.37, 0, 1.05]
WORLD = "sky=0.010,0.014,0.020 ground=0.006,0.006,0.006 ambient=0.22 exposure=1.25 fog=0.02 fog_color=0.012,0.016,0.019"
MARKS = ("rust_run", "slime_streak", "grime")

# name, folder in the library, place, degrees around y
FOUND = [
    ("Tool chest", "metal_tool_chest", [3.05, 0, -2.05], 0), ("Toolbox", "metal_toolbox", [-0.15, 0, 1.0], 25),
    ("Barrel A", "barrel_03", [-3.1, 0, 2.0], 20), ("Barrel B", "Barrel_01", [-2.45, 0, 2.05], 70), ("Barrel C", "barrel_03", [-3.2, 0, -2.0], 130),
    ("Shelves", "steel_frame_shelves_02", [-1.4, 0, 2.1], 180), ("Box", "cardboard_box_01", [-1.4, 1.28, 2.1], 12), ("Crate", "plastic_crate_01", [0.35, 0, 2.1], 8),
    ("Extinguisher", "korean_fire_extinguisher_01", [2.55, 0, -2.15], 10), ("Breakers", "power_box_01", [WEST + 0.2, 1.35, -0.05], 90),
    ("Boots", "rubber_boots", [1.35, 0, 2.15], 160), ("Stool", "painted_wooden_stool", [2.55, 0, 1.3], 30), ("Ladder", "ladder_sectioned_01", [1.05, 0, 2.28], 180),
    ("Radio", "vintage_radio_transceiver", [BENCH[0] + 0.02, 0.91, 0.42], -90), ("Bench lamp", "desk_lamp_arm_01", [BENCH[0] + 0.1, 0.91, 1.75], -120),
    ("Bench box", "metal_toolbox", [BENCH[0] + 0.05, 0.91, 1.3], -78), ("Cleaner", "drain_cleaner", [BENCH[0] - 0.12, 0.91, 0.86], -70),
    ("Spray", "lubricant_spray", [BENCH[0] - 0.02, 0.91, 0.98], 0), ("Tape", "measuring_tape_01", [BENCH[0] - 0.2, 0.91, 1.02], 40),
    ("Gas", "propane_tank", [-1.95, 0, 1.95], 0),
]
OWN = [
    ("Riser", "riser", RISER, 0), ("Pump", "pump", PUMP, -90), ("Bench", "bench", BENCH, -90), ("Switchboard", "switchboard", [1.35, 0, NORTH], 0),
    ("Locker", "locker", [2.35, 0, SOUTH], 180), ("Door", "door", [WEST, 0, 0.95], 90), ("Window", "window", [EAST, shell.WINDOW["low"] + shell.WINDOW["height"] / 2, shell.WINDOW["middle"]], -90),
    ("Wall pipes", "wall_pipes", [0, 0, NORTH], 0), ("Link", "link", [0, 0, 0], 0), ("Mug", "mug", [BENCH[0] - 0.18, 0.908, 0.70], 200), ("Bucket", "bucket", [-1.75, 0, -1.25], 40),
    ("Hose", "hose", [-0.35, 1.55, SOUTH], 180), ("Rag", "rag", [BENCH[0] - 0.36, 0.0, 1.55], 90), ("Notes", "notes", [EAST - 0.075, 1.78, -0.03], -90),
]


# The film plays in German, and so do its signs. english: ok
SAYS = {"pressure": "HOCHDRUCK\nNICHT ÖFFNEN", "stop": "NOT-AUS",
        "days": "SICHERHEIT ZUERST", "count": "TAGE OHNE UNFALL"}      # english: ok


def signs():
    return {
        "pressure": sign("High pressure", YELLOW, patch("plate", "box", 0.5, 0.5, 0.98, 0.62, 0.03), [
            (patch("rim", "box", 0.5, 0.5, 0.93, 0.56, 0.02), BLACK), (patch("field", "box", 0.5, 0.5, 0.90, 0.53, 0.02), YELLOW),
            (words("text", SAYS["pressure"], 0.5, 0.5, 0.10, 1.7), BLACK)]),
        "stop": sign("Emergency stop", WHITE, patch("plate", "box", 0.5, 0.5, 0.98, 0.40, 0.03), [
            (patch("field", "box", 0.5, 0.5, 0.93, 0.34, 0.02), RED), (words("text", SAYS["stop"], 0.5, 0.5, 0.15), WHITE)]),
        "days": sign("Days without an accident", WHITE, patch("plate", "box", 0.5, 0.5, 0.98, 0.70, 0.03), [
            (patch("head", "box", 0.5, 0.27, 0.92, 0.18, 0.02), (0.04, 0.16, 0.09)), (words("title", SAYS["days"], 0.5, 0.27, 0.062), WHITE),
            (words("text", SAYS["count"], 0.5, 0.45, 0.060), BLACK), (words("count", "212", 0.5, 0.66, 0.19), RED)]),
        "pump03": sign("Pump 03", WHITE, words("plate", "P-03", 0.5, 0.5, 0.36), []),
    }


def add_walls(stage):
    for name, at, turn in (("north", [0, 0, NORTH], 0), ("south", [0, 0, SOUTH], 180), ("west", [WEST, 0, 0], 90), ("east", [EAST, 0, 0], -90),
                           ("ceiling", [0, 0, 0], 0), ("floor", [0, 0, 0], 0)):
        stage.model(name.capitalize(), name, at, turn)


def add_things(stage):
    for name, model, at, turn in OWN:
        stage.model(name, model, at, turn)
    stage.set("Window", {"glass.drops": 0.9})
    for name, thing, at, turn in FOUND:
        stage.found(name, thing, at, turn)
    low, length = furniture.RISER
    stage.add("Mass", kind="slime", size=[furniture.BORE * 2 - 0.006, length - 0.02, 0], position=[RISER[0], low + 0.01, RISER[2]],
              props={"slime.level": 0.86, "slime.bubbles": 0.7, "slime.strands": 0, "slime.speed": 0.07, "slime.thickness": 0.75, "slime.roughness": 0.08, "slime.seed": 3})


def add_marks(stage):
    marks.build(stage, MARKS, signs())
    marks.lay(stage, "Sign pressure", "pressure", [WEST, 1.72, -1.5], [0.62, 0.62], (0, 90, 0))
    marks.lay(stage, "Sign pump", "pump03", [-1.55, 1.62, NORTH], [0.8, 0.8], opacity=0.8)
    marks.lay(stage, "Sign stop", "stop", [2.55, 1.62, NORTH], [0.36, 0.36])
    marks.lay(stage, "Sign days", "days", [EAST, 2.38, 0.95], [0.56, 0.56], (0, -90, 0))
    marks.lay(stage, "Run window A", "rust_run", [EAST, 0.98, -1.35], [0.45, 0.6], (0, -90, 0))
    marks.lay(stage, "Run window B", "rust_run", [EAST, 0.95, -0.55], [0.5, 0.65], (0, -90, 0), 0.8)
    marks.lay(stage, "Run riser", "rust_run", [-2.6, 1.9, NORTH], [0.8, 0.9])
    marks.lay(stage, "Leak", "slime_streak", [-1.95, 1.0, NORTH], [0.6, 0.9])
    marks.lay(stage, "Grime riser", "grime", [-2.2, 0, -0.75], [1.7, 1.5], (-90, 0, 0), 0.9)
    marks.lay(stage, "Grime pump", "grime", [0.35, 0, 0.3], [1.8, 1.5], (-90, 40, 0), 0.8)


def add_crew(stage):
    stage.add("Valve", kind="empty", position=[PUMP[0], 1.0, KARL[2]])
    stage.add("Gaze", kind="empty", position=[RISER[0], 1.5, RISER[2]])       # where the two look when the glass breaks
    for name, at, turn in (("Karl", KARL, -90), ("Mara", MARA, 90)):
        stage.add(name, kind="empty", position=at, rotation=[0, turn, 0], props={"node.asset": "models/%s.glb" % name.lower(), "renderer.enabled": 1})


def build(stage):
    stage.add("World", kind="empty", props={"environment": WORLD})
    add_walls(stage)
    add_things(stage)
    add_marks(stage)
    add_crew(stage)
    room_light.build(stage)
    stage.add("Camera", kind="camera", position=[1.75, 1.66, 0.7], look_at=[-0.85, 1.5, 0], tag="MainCamera")

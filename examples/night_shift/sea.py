"""The platform in the storm as a scene. Legs, braces, rails and the materials come from examples/storm_sea."""
import os

import platform_set
import rig

SCENE = "scenes/sea.daidalos"
DECK = rig.DECK
NIGHT = "sky=0.014,0.021,0.034 ground=0.005,0.007,0.010 ambient=0.6 exposure=1.5 fog=0.0022 fog_color=0.010,0.015,0.022 shadow_extent=120"
HORIZON = "0:0.026,0.034,0.046;0.1:0.018,0.026,0.040;0.4:0.009,0.014,0.025;1:0.004,0.008,0.015"
MOON = [-0.55, 0.40, -0.73]
STEEL = {"yellow": ((1.3, 0.82, 0.20), 2.2), "plate": ((0.55, 0.40, 0.36), 2.2)}      # tints of the rusting steel, metres a repeat
PLAIN = {"dark": ((0.05, 0.055, 0.06), 0.55, 0.6), "paint": ((0.55, 0.32, 0.05), 0.5, 0.0)}

# model, place on the deck, degrees around y
ON_DECK = [("quarters", [-9.3, DECK, -7.5], 0), ("derrick", [8.6, DECK, -6.5], 0), ("process", [3.6, DECK, 7.4], 0),
           ("crane", [-13.2, DECK, 9.6], 148), ("flare_boom", [16.4, DECK + 0.6, 4.0], 12)]
# the glowing material of a model, the fuse it hangs on; all that does not glow is baked into one named like the model
GLOWS = [("quarters", "window_warm", "FuseQuarters"), ("quarters", "window_cold", "FuseDeck"), ("derrick", "flood", "FuseDerrick"), ("derrick", "beacon", "FuseDerrick"),
         ("process", "flood", "FuseDeck"), ("crane", "window_cold", "FuseDeck"), ("crane", "beacon", "FuseDerrick")]
FUSES = ("FuseQuarters", "FuseDerrick", "FuseDeck", "FuseFlare")
# name, fuse, place, colour, brightness, reach
LAMPS = [("Glow quarters south", "FuseQuarters", [-9.3, DECK + 6, 1.0], "warm", 60, 30), ("Glow quarters west", "FuseQuarters", [-20.0, DECK + 6, -7.5], "warm", 45, 28),
         ("Glow derrick foot", "FuseDerrick", [8.6, DECK + 7, 0.5], "warm", 120, 34), ("Glow derrick top", "FuseDerrick", [8.6, DECK + 28, -1.0], "warm", 70, 30),
         ("Glow process", "FuseDeck", [1.8, DECK + 5.0, 13.5], "warm", 90, 30)]


def write_materials(stage):
    """The rusting paint of examples/storm_sea in the colours of this platform."""
    folder = stage.folder("materials")

    def write(name, text):
        with open(os.path.join(folder, name + ".daimat"), "w") as f:
            f.write("daidalos-material 1\n" + text)

    for name, (color, roughness, metallic) in PLAIN.items():
        write(name, "color %g %g %g\nroughness %g\nmetallic %g\n" % (*color, roughness, metallic))
    for name, color in rig.GLASS.items():
        write("lit_" + name, "color %g %g %g\nemissive_color %g %g %g\nemissive 14\n" % (*color, *color))
    stage.order("texture.bake", texture="rust", out=os.path.join(folder, "rust"), material=os.path.join(folder, "rust.daimat"))
    with open(os.path.join(folder, "rust.daimat")) as f:
        lines = [line for line in f if not line.startswith(("daidalos", "color", "triplanar"))]
    for name, (tint, tile) in STEEL.items():
        write(name, "color %g %g %g\ntriplanar_scale %g\n" % (*tint, tile) + "".join(lines))
    return {name: "materials/%s.daimat" % name for name in (*PLAIN, *STEEL)}


def add_platform(stage):
    steel = write_materials(stage)
    rig.add_legs(stage, steel)
    rig.add_braces(stage, steel)
    stage.add("Deck", size=rig.DECK_SIZE, position=[0, DECK - rig.DECK_SIZE[1] / 2, 0], props={"material": steel["plate"]})
    stage.add("Cellar", size=[26, 2.4, 19], position=[0, DECK - 2.2, 0], props={"material": steel["dark"]})
    rig.add_rails(stage, "Rail", [0, DECK, 0], [rig.DECK_SIZE[0] - 0.3, rig.DECK_SIZE[2] - 0.3], steel, "nsew")
    stage.add("Generator", kind="empty", props={"power.supply": 90000})
    for fuse in FUSES:
        stage.add(fuse, kind="empty", props={"power.from": "Generator", "power.fuse": 50000})
    for name, at, turn in ON_DECK:
        stage.model(name.capitalize(), "%s#%s" % (name, name), at, turn)


def add_lights(stage):
    places = {name: (at, turn) for name, at, turn in ON_DECK}
    for name, part, fuse in GLOWS:
        at, turn = places[name]
        stage.model("%s %s" % (name, part), "%s#%s" % (name, part), at, turn, props={"power.from": fuse, "power.load": 100, "rigidbody.enabled": False})
    for name, fuse, at, glass, brightness, reach in LAMPS:
        stage.add(name, kind="light", light="point", position=at, intensity=brightness, range=reach,
                  props={"light.color": rig.GLASS[glass], "power.from": fuse, "power.load": 400})
    for i, (x, z) in enumerate(((-6, 13.8), (8, 13.8), (0, -13.8))):
        stage.add("Flood %d" % i, kind="light", light="spot", position=[x, DECK - 0.8, z], look_at=[x * 1.6, 0, z * 2.4], intensity=260, range=100,
                  props={"light.color": rig.GLASS["cold"], "light.cone": 74, "power.from": "FuseDeck", "power.load": 900})


def add_flare(stage):
    """Gas that burns at the end of the boom, blown flat by the storm."""
    tip = platform_set.flare_tip(ON_DECK[-1][1], ON_DECK[-1][2])
    stage.add("Flare", kind="fire", position=tip, size=[1.6, 0, 1.6], props={
        "emitter.sizeStart": 2.6, "emitter.sizeEnd": 0.8, "emitter.speed": 9, "emitter.rate": 60, "emitter.life": 0.9, "emitter.glow": 7,
        "light.intensity": 420, "light.range": 90, "light.color": [1.0, 0.45, 0.13], "light.flicker": 0.5})


def add_weather(stage):
    stage.add("World", kind="empty", props={"environment": NIGHT})
    stage.add("Moon", kind="light", light="sun", look_at=MOON, intensity=0.3, props={"light.color": [0.60, 0.74, 1.0]})
    stage.add("Sky", kind="sky", props={
        "sky.sunward": HORIZON, "sky.toward": MOON, "sky.clouds": 0.8, "sky.heaps": 0.35, "sky.cloudLow": [0.024, 0.030, 0.040], "sky.cloudLowUp": 0.1,
        "sky.cloudHigh": [0.040, 0.050, 0.068], "sky.cloudHighUp": 0.6, "sky.cloudDrift": [0.004, 0, 0.005]})
    stage.add("Sea", kind="water", position=[0, 0, 0], size=[16000, 0, 16000], props={
        "water.color": [0.006, 0.022, 0.026], "water.deepColor": [0.002, 0.009, 0.013], "water.waveStrength": 0.5,
        "water.waveSize": 2.2, "water.flow": [0.5, 0, 0.6], "water.seaHeight": 9, "water.seaLength": 170})
    stage.add("Weather", kind="storm", props={"storm.strength": 1, "storm.lightning": 0})
    stage.add("Bolt", kind="empty", position=[-300, -1, -700])
    stage.behave("Bolt", "bolt.js")


def build(stage):
    add_weather(stage)
    add_platform(stage)
    add_lights(stage)
    add_flare(stage)
    stage.add("Camera", kind="camera", position=[-52, 9, 88], look_at=[0, 22, 0], tag="MainCamera", props={"camera.near": 0.3, "camera.far": 9000})

"""The car: one rigidbody with four wheels, its shell and its sounds."""
import json
import os

HALF_TRACK, FRONT, REAR, RADIUS = 0.765, -1.38, 1.32, 0.33
MIDDLE = 0.57                           # metres: height of the body's middle above the road
DENSITY = 300                           # gives about 1300 kg
MODELS = ("coupe_body", "coupe_wheel")
HULL = {"name": "coupe_hull", "materials": {"plain": {"color": [0.2, 0.2, 0.2]}}, "parts": [
    {"name": "floor", "material": "plain", "shape": {"type": "box", "size": [1.6, 0.3, 2.5]}, "copies": [{"at": [0, -0.17, 0]}]},
    {"name": "ends", "material": "plain", "shape": {"type": "box", "size": [1.6, 0.24, 4.2]}, "copies": [{"at": [0, 0.02, 0]}]},
    {"name": "cabin", "material": "plain", "shape": {"type": "box", "size": [1.16, 0.52, 1.7]}, "copies": [{"at": [0, 0.40, 0.25]}]}]}
# Mostly the rush of rubber over stone, the tone low and thin: a clear one near 1 kHz and above hurts after a minute.
SKID = {"duration": 2.0, "loop": True, "tail": 0, "peak": -8, "layers": [
    {"source": "pink", "filter": "bandpass", "cutoff": 620, "q": 1.6, "voices": 2, "width": 0.4, "gain": 0},
    {"source": "triangle", "freq": 548, "filter": "lowpass", "cutoff": 900, "gain": -19},
    {"source": "triangle", "freq": 587, "filter": "lowpass", "cutoff": 900, "gain": -21},
    {"source": "brown", "filter": "bandpass", "cutoff": 260, "q": 0.8, "gain": -5}]}


def hull(builder):
    """What bumps: a low floor between the wheels, nose and tail higher up so that they clear the foot of a ramp, and
    a narrow cabin, so that it can lie on its roof."""
    recipe = os.path.join(builder.folder("models"), "coupe_hull.json")
    with open(recipe, "w") as f:
        json.dump(HULL, f, indent=1)
    builder.order("model.build", recipe=recipe, out=recipe.replace(".json", ".glb"), hitbox=True)


def sounds(builder):
    builder.order("sound.build", project=builder.project, name="engine", template="engine", rpm=2500)
    builder.order("sound.build", project=builder.project, name="skid", recipe=SKID)
    builder.order("touch.sounds", project=builder.project)


def add(builder, name, at, yaw=0):
    builder.models(MODELS)
    hull(builder)
    sounds(builder)
    x, y, z = at
    builder.add(name, position=[x, y + MIDDLE, z], size=[1.6, 0.66, 4.2], rotation=[0, yaw, 0], motion="dynamic", props={
        "node.asset": "models/coupe_hull.glb", "renderer.enabled": 0, "rigidbody.density": DENSITY, "vehicle.enabled": 1,
        "vehicle.engineTorque": 420, "vehicle.brakeTorque": 2600, "vehicle.suspensionTravel": 0.26,
        "vehicle.suspensionFrequency": 1.7, "vehicle.suspensionDamping": 0.55, "vehicle.antiRoll": 12000})
    # the model looks along +Z, a vehicle drives along -Z
    builder.add("Shell", parent=name, kind="empty", position=[0, -MIDDLE, 0], rotation=[0, 180, 0],
                props={"node.asset": "models/coupe_body.glb", "renderer.enabled": 1})
    for wheel, side, z in (("WheelFL", -1, FRONT), ("WheelFR", 1, FRONT), ("WheelRL", -1, REAR), ("WheelRR", 1, REAR)):
        role = {"wheel.steer": 34} if z == FRONT else {"wheel.driven": 1, "wheel.handbrake": 1}
        builder.add(wheel, parent=name, kind="cylinder", position=[side * HALF_TRACK, RADIUS - MIDDLE, z],
                    size=[2 * RADIUS, 0.2, 2 * RADIUS], rotation=[0, 0, -90 * side],
                    props=dict(role, **{"wheel.enabled": 1, "node.asset": "models/coupe_wheel.glb"}))

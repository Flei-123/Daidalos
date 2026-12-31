"""model.rig on models as they come from elsewhere: no skeleton, any facing, any unit."""
import json
import math
import os

from glb_gait import body_motion
from glb_skinning import stretch
from glb_strip_skin import strip

WORST_STRETCH = 0.06   # longest any edge may grow, share of the body height
LEAST_BOB = 0.015      # rise and fall of hips and chest, share of the leg
LEAST_BEND = {"spine": 1.0, "neck": 2.0, "head": 2.0}   # degrees against the parent
LEAST_SWAY = 4.0       # degrees pelvis and chest turn
MOST_HEAD_TURN = 6.0   # the head stays roughly level


def contents(path):
    with open(path, "rb") as handle:
        return handle.read()


def dog_recipe():
    def capsule(a, b, radius):
        return {"shape": "capsule", "a": a, "b": b, "radius": radius}
    nodes = [capsule([0, 0.62, -0.4], [0, 0.64, 0.35], 0.16), capsule([0, 0.68, 0.4], [0, 0.95, 0.62], 0.08),
             capsule([0, 0.95, 0.62], [0, 0.93, 0.82], 0.09)]
    for x in (0.14, -0.14):
        nodes += [capsule([x, 0.55, z], [x, 0.04, z], 0.05) for z in (0.32, -0.38)]
    return {"name": "dog", "materials": {"fur": {"color": [0.4, 0.3, 0.2]}},
            "parts": [{"name": "body", "material": "fur", "triangles": 1500,
                       "shape": {"type": "sdf", "cell": 0.02, "blend": 0.04, "nodes": nodes}}]}


def walks_whole(dai, check, model, what):
    applied = dai.ok("motion.apply", model=model, clips=["walk"], out=model)
    quality = applied["clips"][0]["quality"]
    check(quality["foot_slide_cm"] < 1 and quality["foot_below_floor_cm"] < 1,
          "%s walks on its feet: %s" % (what, quality))
    surface = stretch(model, "walk")
    check(surface["torn_edges"] == 0 and surface["worst_stretch"] < WORST_STRETCH,
          "%s walks without cracks: %s" % (what, surface))


def walks_with_its_body(check, model, what):
    body = body_motion(model, "walk")
    check(min(body["hips_bob"], body["chest_bob"]) > LEAST_BOB and body["back_tilt"] > LEAST_BOB,
          "%s rises, sinks and tilts its back: %s" % (what, body))
    check(all(body["bend"][joint] > least for joint, least in LEAST_BEND.items()),
          "%s moves spine, neck and head: %s" % (what, body["bend"]))
    check(min(body["turn"]["hips"], body["turn"]["upper_chest"]) > LEAST_SWAY,
          "%s sways pelvis and chest: %s" % (what, body["turn"]))
    check(body["turn"]["head"] < MOST_HEAD_TURN, "%s holds its head level: %s" % (what, body["turn"]))


def turned_and_shrunk(dai, check, source, out_dir, kind):
    """The same figure looking along +X, a hundredth of the size."""
    bare = os.path.join(out_dir, "turned_%s.glb" % kind)
    half = math.sqrt(0.5)
    strip(source, bare, rotation=[0, half, 0, half], scale=[0.01, 0.01, 0.01])
    answer = dai.ok("model.rig", model=bare, out=bare)
    check(answer["kind"] == kind and answer["yaw"] == 90,
          "a turned %s is read from its shape: %s %s" % (kind, answer["kind"], answer["yaw"]))
    walks_whole(dai, check, bare, "a turned %s" % kind)


def rig_checks(dai, check, out_dir, walker):
    """A biped gets its skeleton back, a four legged animal one of its own, and both walk."""
    rigged, again = os.path.join(out_dir, "rigged_a.glb"), os.path.join(out_dir, "rigged_b.glb")
    answer = dai.ok("model.rig", model=walker, out=rigged)
    dai.ok("model.rig", model=walker, out=again)
    check(contents(rigged) == contents(again), "rigging twice gives the same bytes")
    knee = answer["joints"]["knee_l"]
    check(answer["kind"] == "biped" and abs(knee[0] - 0.115) < 0.06 and abs(knee[1] - 0.52) < 0.08,
          "the knee of the explorer is found: %s %s" % (answer["kind"], knee))
    turned_and_shrunk(dai, check, rigged, out_dir, "biped")
    walks_whole(dai, check, rigged, "a freshly rigged figure")
    recipe, dog = os.path.join(out_dir, "dog.json"), os.path.join(out_dir, "dog.glb")
    with open(recipe, "w") as handle:
        json.dump(dog_recipe(), handle)
    dai.ok("model.build", recipe=recipe, out=dog)
    beast = dai.ok("model.rig", model=dog, out=dog)
    paw = beast["joints"]["wrist_l"]
    check(beast["kind"] == "quadruped" and abs(paw[0] - 0.14) < 0.04 and abs(paw[2] - 0.32) < 0.06,
          "a dog's front leg is found: %s %s" % (beast["kind"], paw))
    turned_and_shrunk(dai, check, dog, out_dir, "quadruped")
    walks_whole(dai, check, dog, "a dog")
    walks_with_its_body(check, dog, "a dog")
    dai.error("E_BAD_PARAM", "motion.apply", model=dog, clips=["sit_talking"], out=dog)

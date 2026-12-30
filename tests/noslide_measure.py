"""How far planted feet creep over the floor, measured from the joint places film.check hands
out, not from anything the engine believes about contacts. Used by tests/agent_noslide.py;
run by itself it prints the whole table (before/after).

    DAI=build/dai python3 tests/noslide_measure.py
"""
import json
import math
import os
import sys

from agent_film_figures import WALKER

FPS = 60
SECONDS = 4.0
SETTLED = 0.8               # s before the measure starts: the walk has set off
FLAT = 0.015                # m above its lowest a sole still is on the floor
RADIUS = 2.0                # m, the curve
SLOPE = math.radians(8)
SPEEDS = (0.6, 1.4, 3.0)
FEET = (("ankle_l", "toe_l"), ("ankle_r", "toe_r"), ("wrist_l", "hand_l"), ("wrist_r", "hand_r"))

# The hand written walk of a game character (angles by eye, no speed, no contacts).
LEGS = {"thigh_l": [[0, -25], [0.12, -20], [0.3, -4], [0.48, 13], [0.6, 12], [0.73, -10], [0.87, -27]],
        "knee_l": [[0, 4], [0.12, 14], [0.3, 6], [0.48, 10], [0.6, 36], [0.73, 60], [0.87, 28]],
        "ankle_l": [[0, 4], [0.12, 6], [0.3, -2], [0.48, -10], [0.6, 4], [0.73, -10], [0.87, -4]]}
RECIPE_WALK = {"name": "walk", "duration": 1.05, "twin_phase": 0.5, "tracks": [
    {"joint": joint, "cycle": [[u, angle, 0, 0] for u, angle in poses]} for joint, poses in LEGS.items()]}


def build_models(dai, project):
    from agent_rig import dog_recipe
    models = {"recipe": dict(WALKER, name="recipe", clips=[RECIPE_WALK, {"name": "idle", "motion": "idle_neutral"}]),
              "library": dict(WALKER, name="library"), "dog": dog_recipe()}
    for name, recipe in models.items():
        path = os.path.join(project, name + ".json")
        with open(path, "w") as handle:
            json.dump(recipe, handle)
        out = os.path.join(project, name + ".glb")
        dai.ok("model.build", recipe=path, out=out)
        if name == "dog":
            dai.ok("model.rig", model=out, out=out)
            dai.ok("motion.apply", model=out, clips=["walk"], out=out)
    for name in models:
        dai.ok("project.create", path=os.path.join(project, name))
        os.makedirs(os.path.join(project, name, "assets"), exist_ok=True)
        os.replace(os.path.join(project, name + ".glb"), os.path.join(project, name, "assets", name + ".glb"))
        dai.ok("scene.add", project=os.path.join(project, name), name="Walker", kind="empty", position=[0, 0, 0],
               rotation=[0, 0, 0], props={"node.asset": name + ".glb", "renderer.enabled": 1})


def place(path, speed, t):
    """Where the node is and which way it looks after t seconds (yaw in degrees, +Z = 0)."""
    way = speed * t
    if path == "curve":
        angle = way / RADIUS
        return (RADIUS * (1 - math.cos(angle)), 0.0, RADIUS * math.sin(angle)), math.degrees(angle)
    if path == "slope":
        return (0.0, way * math.tan(SLOPE), way), 0.0
    return (0.0, 0.0, way), 0.0


def film_text(path, speed):
    times = [i * 0.125 for i in range(int(SECONDS / 0.125) + 1)]
    places = [place(path, speed, t) for t in times]
    positions = " ".join("%g:%.4f,%.4f,%.4f" % (t, *p) for t, (p, _) in zip(times, places))
    turns = " ".join("%g:0,%.3f,0" % (t, yaw) for t, (_, yaw) in zip(times, places))
    return ("size 320x180\nfps %d\nscene scenes/main.daidalos\neffects look=plain quality=low\n"
            "shot walk 0 %g warmup=1\n  cam.eye 9,2,3\n  cam.target 0,0.5,3\n  Walker.anim walk\n"
            "  Walker.transform.position %s ease=linear\n  Walker.transform.rotation %s ease=linear\n"
            % (FPS, SECONDS, positions, turns))


def tracks_of(dai, project, name, text):
    with open(os.path.join(project, name), "w") as handle:
        handle.write(text)
    answer = dai.ok("film.check", project=project, film=name, every=0, size=160, feet=True)
    return {t["joint"]: t["samples"] for t in answer["feet"]}


def heights(samples, path):
    rise = math.tan(SLOPE) if path == "slope" else 0.0
    return [joint[1] - rise * joint[2] for _, _, joint in samples]


def flat_pictures(tracks, ankle, toe):
    """The pictures in which both ends of a foot are on level ground."""
    flat = None
    for name in (ankle, toe):
        if name not in tracks:
            continue
        high = heights(tracks[name], "straight")
        low = min(h for h, (t, _, _) in zip(high, tracks[name]) if t >= SETTLED)
        mine = [h < low + FLAT for h in high]
        flat = mine if flat is None else [a and b for a, b in zip(flat, mine)]
    return flat


def creep(samples, flat):
    """Worst way in cm a joint moves over the floor within one stance, and the stances seen.
    The first and last flat picture of a stance belong to the touchdown and the lift off."""
    worst, stances, stance = 0.0, 0, []
    for (t, _, joint), stands in list(zip(samples, flat)) + [((0, None, None), False)]:
        if stands and t >= SETTLED:
            stance.append(joint)
            continue
        inner = stance[1:-1]
        stance = []
        if inner:
            stances += 1
            worst = max(worst, max(100 * math.hypot(p[0] - inner[0][0], p[2] - inner[0][2]) for p in inner))
    return worst, stances


def measure(dai, project, model, speed):
    """{path: (creep cm, stances)}. The planted pictures come from the straight walk on level
    ground: the same way per second lifts the same feet at the same time on every path."""
    folder = os.path.join(project, model)
    runs = {path: tracks_of(dai, folder, "%s.film" % path, film_text(path, speed))
            for path in ("straight", "curve", "slope")}
    feet = FEET if model == "dog" else FEET[:2]     # people have wrists and hands too
    flats = {ankle: flat_pictures(runs["straight"], ankle, toe) for ankle, toe in feet}
    out = {}
    for path, tracks in runs.items():
        seen = [creep(tracks[ankle], flat) for ankle, flat in flats.items()]
        out[path] = (max(c for c, _ in seen), min(s for _, s in seen))
    return out


def print_rows(dai, tmp, models, speeds):
    for model in models:
        for speed in speeds:
            row = measure(dai, tmp, model, speed)
            print("%-8s %.1f m/s  " % (model, speed)
                  + "  ".join("%s %5.1f cm (%d)" % (p, c, s) for p, (c, s) in row.items()), flush=True)


if __name__ == "__main__":
    import tempfile
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    with tempfile.TemporaryDirectory() as tmp:
        build_models(session, tmp)
        print_rows(session, tmp, sys.argv[1:] or ("recipe", "library", "dog"), SPEEDS)
        session.close()

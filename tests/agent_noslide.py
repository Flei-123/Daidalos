"""Walking figures do not slide: a planted foot stays within 1 cm of where it came down, for
a hand written walk, a library walk and a four legged one, however the node moves.

    DAI=build/dai python3 tests/agent_noslide.py
"""
import math
import os

import noslide_measure as measure

MOST_CM = 1.0
# (model, m/s): one speed each keeps the gate short, noslide_measure.py has the whole table.
# The dog at 3 m/s lifts its paws for a few ticks only: the case the curve tells apart.
WALKS = (("recipe", 0.6), ("recipe", 3.0), ("library", 1.4), ("dog", 1.4), ("dog", 3.0))


def stopping(t):
    """Sets off slowly, walks, comes to a stop at 2.5 s."""
    if t < 1.0:
        return (0.0, 0.0, 0.5 * t * t), 0.0
    return (0.0, 0.0, 0.5 + min(t - 1.0, 1.5)), 0.0


def backwards(t):
    return (0.0, 0.0, -0.8 * t), 0.0


def turning(t):
    return (0.0, 0.0, 0.0), 90.0 * min(t, 2.5)


def own_path(dai, folder, name, places, extra=""):
    """(creep cm, stances) of a level path that gives its own planted pictures."""
    times = [i * 0.125 for i in range(int(measure.SECONDS / 0.125) + 1)]
    spots = [places(t) for t in times]
    text = measure.film_text("straight", 1.0).split("  Walker.transform")[0]
    text += "  Walker.transform.position %s ease=linear\n  Walker.transform.rotation %s ease=linear\n%s" % (
        " ".join("%g:%.4f,%.4f,%.4f" % (t, *p) for t, (p, _) in zip(times, spots)),
        " ".join("%g:0,%.3f,0" % (t, yaw) for t, (_, yaw) in zip(times, spots)), extra)
    tracks = measure.tracks_of(dai, folder, name, text)
    seen = [measure.creep(tracks[ankle], measure.flat_pictures(tracks, ankle, toe)) for ankle, toe in measure.FEET[:2]]
    return max(c for c, _ in seen), sum(s for _, s in seen)


# Moves itself and asks for its own pace: once it travels, the ground decides.
SCRIPTED = """
var z = 0;
var t = 0;
function frame() {
  t += state.dt;
  if (t <= 2) z += 1.2 * state.dt;
  self.position = [0, 0, z];
  kit.clip(self, "walk", { speed: 2.5 });
}
"""


def paced_script(dai, check, tmp):
    """Footfalls of a walker that passes `speed` come at the rate of its way, not of `speed`."""
    project = os.path.join(tmp, "recipe")
    dai.ok("scene.add", project=project, name="Floor", size=[8, 0.2, 12], position=[0, -0.1, 2], motion="static",
           props={"touch.material": "stone"})
    dai.ok("script.write", project=project, path="paced.js", source=SCRIPTED)
    dai.ok("scene.set", project=project, node="Walker", script="paced.js")
    dai.ok("sim.start", project=project)
    dai.ok("sim.step", ticks=240)
    events = dai.ok("state.events", kind="touch", limit=200)["events"]
    ticks = [e["tick"] for e in events if e["a"] == "touch_stone_step"]
    # while it travels (two seconds) a step every 0.6 s; at 2.5 times that pace one every 0.25 s
    gaps = [b - a for a, b in zip(ticks, ticks[1:]) if b <= 120]
    check(len(gaps) >= 2 and min(gaps) > 25, "kit.clip speed is ignored while the node travels: steps at %s" % ticks)


def noslide_checks(dai, check, tmp):
    os.makedirs(tmp, exist_ok=True)
    measure.build_models(dai, tmp)
    for model, speed in WALKS:
        for path, (cm, stances) in measure.measure(dai, tmp, model, speed).items():
            check(stances > 0 and cm < MOST_CM, "%s at %g m/s, %s: a planted foot creeps %.1f cm in %d stances"
                  % (model, speed, path, cm, stances))
    folder = os.path.join(tmp, "recipe")
    for name, places in (("stop", stopping), ("back", backwards), ("turn", turning)):
        cm, stances = own_path(dai, folder, name + ".film", places)
        check(stances > 0 and cm < MOST_CM, "%s: a planted foot creeps %.1f cm in %d stances" % (name, cm, stances))
    # the control: the author's own pace switches the walk off, and the measure has to see it
    cm, _ = own_path(dai, folder, "paced.film", lambda t: ((0.0, 0.0, 1.4 * t), 0.0), "  Walker.anim_speed 0:0.5\n")
    check(cm > 5 * MOST_CM, "a walk at its author's pace slides: %.1f cm" % cm)
    paced_script(dai, check, tmp)


if __name__ == "__main__":
    import sys
    import tempfile
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    with tempfile.TemporaryDirectory() as tmp:
        noslide_checks(session, test_agent.check, tmp)
        session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

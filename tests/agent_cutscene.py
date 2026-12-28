"""A sequence in the running game (docs/FILM.md "In the game"), driven through
build/dai on examples/arrival: the camera rides the boat, the blink cuts in the
dark, the handover does not jump, and a skip ends in the watched state.

    DAI=$PWD/build/dai python3 tests/agent_cutscene.py <empty folder>
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples", "arrival"))
import scene as arrival                                                        # noqa: E402

SHOT = {"width": 480, "height": 270}
HZ, LENGTH = 60, 40 * 60
MOST_METRES, MOST_DEGREES = 0.001, 0.1


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def view(dai):
    return value(dai, "kit.cutscene.view()")


def status(dai):
    return value(dai, "kit.cutscene.status()")


def direction(v):
    d = [v["look"][i] - v["eye"][i] for i in range(3)]
    length = math.sqrt(sum(x * x for x in d))
    return [x / length for x in d]


def jump(a, b):
    """Metres and degrees between two views."""
    metres = math.dist(a["eye"], b["eye"])
    cosine = sum(x * y for x, y in zip(direction(a), direction(b)))
    return metres, math.degrees(math.acos(max(-1.0, min(1.0, cosine))))


def state_checksum(dai):
    return dai.ok("state.query", nodes=["Player"])["checksum"]


def brightness(dai, png_samples, path):
    dai.ok("render.shot", out=path, **SHOT)
    _, _, pixels = png_samples(path)
    return sum(sum(p[:3]) / 3 for p in pixels) / len(pixels)


def caption_box(png_samples, path):
    """Whether the dark ground of a caption is at the right end of where the
    dock line stands; deck and sea are much lighter there."""
    width, _, pixels = png_samples(path)
    x, y = 412, 208
    return sum(pixels[y // 4 * (width // 4) + x // 4][:3]) / 3 < 100


def cutscene_checks(dai, check, out_dir, png_samples):
    project = os.path.join(out_dir, "Arrival")
    arrival.build(dai, project)

    def step_to(tick, **held):
        now = dai.ok("sim.step", ticks=0)["tick"]
        return dai.ok("sim.step", ticks=tick - now, **held)

    def where(name):
        return dai.ok("state.query", nodes=[name])["nodes"][0]["pos"]

    dai.ok("sim.start", project=project, seed=3)
    watched_start(dai, check, step_to, where)

    step_to(5 * HZ)
    check(brightness(dai, png_samples, os.path.join(out_dir, "boat.png")) > 25, "the boat shot is lit")
    step_to(10 * HZ)
    check(brightness(dai, png_samples, os.path.join(out_dir, "blink.png")) < 3, "the lids are shut at the cut")
    captioned = {}
    for seconds, name in ((15, "dock"), (25, "stairs"), (37, "down")):
        step_to(seconds * HZ)
        path = os.path.join(out_dir, name + ".png")
        dai.ok("render.shot", out=path, **SHOT)
        captioned[name] = caption_box(png_samples, path)
    check(captioned["dock"], "a line of the sequence is written below")
    check(not captioned["stairs"], "and gone once its time is over")
    watched = handover_checks(dai, check, step_to, where)
    skip_checks(dai, check, project, watched)


def watched_start(dai, check, step_to, where):
    step_to(1)
    boat, first = where("Boat"), view(dai)
    offset = [first["eye"][i] - boat[i] for i in range(3)]
    check(math.dist(offset, [0, 1.9, 1.6]) < 0.02, "the camera sits on the boat: %s" % offset)
    before = where("Player")
    step_to(90, hold=["w"])
    check(math.dist(before, where("Player")) < 0.02, "no control during the sequence")
    moved = where("Boat")
    # the track eases in: well under its mean speed this early
    check(boat[2] - moved[2] > 0.5, "the boat moves")
    ride = view(dai)["eye"][2] - first["eye"][2]
    check(abs(ride - (moved[2] - boat[2])) < 0.2, "and the camera with it")


def handover_checks(dai, check, step_to, where):
    step_to(LENGTH - 1)
    last = view(dai)
    check(status(dai)["playing"], "still playing one tick before the end")
    dai.ok("sim.step", ticks=2)
    checksum = state_checksum(dai)
    first = view(dai)
    done = status(dai)
    check(done["done"] and not done["playing"], "over after forty seconds: %s" % done)
    metres, degrees = jump(last, first)
    print("handover jump: %.4f mm, %.4f degrees" % (metres * 1000, degrees))
    check(metres <= MOST_METRES and degrees <= MOST_DEGREES, "no jump into the player's eyes")
    check(math.dist(first["eye"], where("Eyes")) <= MOST_METRES, "the picture is the player's camera")
    check(direction(first)[1] < -0.4, "and the player looks down: %s" % direction(first))
    dai.ok("sim.step", ticks=3, mouse=[200, 0, 0])
    check(jump(first, view(dai))[1] > 1, "the mouse turns the player again")
    return checksum, first


def skip_checks(dai, check, project, watched):
    """The same run with the skip key held: fast forwarding is a matter of the
    frame loop, the state must not care that the key was down."""
    checksum, seen = watched
    dai.ok("sim.start", project=project, seed=3)
    dai.ok("sim.step", ticks=1)
    dai.ok("sim.step", ticks=89, hold=["space"])
    now = status(dai)
    check(now["held"] == 1 and now["skipping"], "holding the key asks for a skip: %s" % now)
    dai.ok("sim.step", ticks=LENGTH + 1 - 90, hold=["space"])
    check(status(dai)["done"], "the skipped run ends too")
    metres, degrees = jump(seen, view(dai))
    print("skipped against watched: %.4f mm, %.4f degrees" % (metres * 1000, degrees))
    check(metres <= MOST_METRES and degrees <= MOST_DEGREES, "the same picture as after watching")
    check(state_checksum(dai) == checksum, "the same state as after watching")


if __name__ == "__main__":
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    session = test_agent.Dai()
    cutscene_checks(session, test_agent.check, os.path.abspath(sys.argv[1]), test_agent.png_samples)
    session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

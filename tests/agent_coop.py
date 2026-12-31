"""Two headless game processes in one co-op room over UDP, with 100 ms delay each
way, 20 ms jitter and 2 % loss. The stutter gate: what one sees of the other
player must move as evenly as the player itself does.

    python3 tests/agent_coop.py <scratch dir>        (DAI=build/dai)

Both processes are stepped one tick at a time in turns and the bad line is timed
in ticks, so a loaded machine changes nothing in the numbers."""
import math
import os
import time

from example_scene import example_scene

LINE = {"lag": 100, "jitter": 20, "loss": 2}
TICK = 1.0 / 60
SPEED = 3.0                             # player.js
# The largest step of the shown player per frame, against its true step.
MAX_JUMP = 1.5 * SPEED * TICK
MAX_STALLS = 0                          # frames standing while the player walks
MAX_ERROR = 0.08                        # metres, at the moment that is shown


def value(dai, code):
    return dai.ok("script.eval", code=code)["value"]


def options(port, **more):
    return ", ".join("%s: %s" % kv for kv in dict(LINE, port=port, **more).items())


class Room:
    """Host and guest, stepped together."""

    def __init__(self, host, guest, project):
        self.host, self.guest, self.project = host, guest, project

    def open(self, check, port, **line):
        for dai in (self.host, self.guest):
            dai.ok("sim.start", project=self.project)
        code = value(self.host, "kit.net.host({%s})" % options(port, **line))
        check(bool(code) and len(code) == 6, "the host gets a lobby code: %s" % code)
        value(self.guest, "kit.net.join('%s', {%s, seed: 2})" % (code, options(port, **line)))
        for _ in range(240):
            self.step()
            if value(self.guest, "kit.net.status()") == "joined":
                break
        check(value(self.guest, "kit.net.status()") == "joined", "the guest finds the room by its code")

    def step(self, host_keys=(), guest_keys=()):
        for dai, keys in ((self.host, host_keys), (self.guest, guest_keys)):
            dai.ok("sim.step", ticks=1, hold=list(keys))
        # The datagram has to cross loopback before the next tick reads it.
        time.sleep(0.001)

    def walk(self, ticks, host_keys=(), guest_keys=()):
        for _ in range(ticks):
            self.step(host_keys, guest_keys)


def pose_of(dai, name, slot):
    """(true time, position) on the owner, or (shown time, shown position)."""
    return value(dai, "[kit.net.clock(), kit.net.shown(%d), node.getPos(scene.find('%s'))]" % (slot, name))


def at_time(samples, moment):
    for (t0, p0), (t1, p1) in zip(samples, samples[1:]):
        if t0 <= moment <= t1:
            f = (moment - t0) / (t1 - t0) if t1 > t0 else 0
            return [a + (b - a) * f for a, b in zip(p0, p1)]
    return None


def walking(truth, moment):
    """At full speed one way around `moment`: not at a start or a turn, where
    standing for a frame is what really happens between two snapshots."""
    before, after = at_time(truth, moment - 2 * TICK), at_time(truth, moment + 2 * TICK)
    return bool(before and after) and math.dist(before, after) > 0.8 * SPEED * 4 * TICK


def measure(room, owner, viewer, name, slot, segments):
    """Walks `name` on its owner and compares what the viewer shows of it."""
    truth, shown = [], []
    for keys, ticks in segments:
        for _ in range(ticks):
            room.step(**{"host_keys" if owner is room.host else "guest_keys": keys})
            clock, _, position = pose_of(owner, name, slot)
            truth.append((clock, position))
            _, moment, position = pose_of(viewer, name, slot)
            shown.append((moment, position))
    result = {"error": 0.0, "jump": 0.0, "stalls": 0, "frames": 0}
    for (_, before), (moment, now) in zip(shown, shown[1:]):
        true_position = at_time(truth, moment)
        if true_position is None:
            continue
        step = math.dist(before, now)
        result["frames"] += 1
        result["error"] = max(result["error"], math.dist(true_position, now))
        result["jump"] = max(result["jump"], step)
        if step < 0.3 * SPEED * TICK and walking(truth, moment):
            result["stalls"] += 1
    return result


def smooth(result):
    return result["jump"] <= MAX_JUMP and result["stalls"] <= MAX_STALLS and result["error"] <= MAX_ERROR


def report(label, r):
    print("  %-22s error %.3f m, largest step %.3f m (true %.3f), stalls %d, %d frames"
          % (label, r["error"], r["jump"], SPEED * TICK, r["stalls"], r["frames"]))


BACK_AND_FORTH = [(["d"], 80), (["a"], 120), (["d"], 80)]


def stutter_checks(room, check):
    seen = measure(room, room.host, room.guest, "PlayerA", 0, BACK_AND_FORTH)
    report("guest sees host", seen)
    check(seen["frames"] > 200 and smooth(seen), "the guest sees the host walk without stutter: %s" % seen)
    seen = measure(room, room.guest, room.host, "PlayerB", 1, BACK_AND_FORTH)
    report("host sees guest", seen)
    check(seen["frames"] > 200 and smooth(seen), "the host sees the guest walk without stutter: %s" % seen)


def position(dai, name):
    return value(dai, "node.getPos(scene.find('%s'))" % name)


def use_checks(room, check):
    """The guest walks to the lever and pulls it; the door opens for both."""
    room.walk(120, guest_keys=["a"])
    room.walk(75, guest_keys=["w"])
    room.walk(3, guest_keys=["e"])
    room.walk(150)
    for dai, who in ((room.host, "host"), (room.guest, "guest")):
        check(position(dai, "Door")[0] > 2.5, "the door is open on the %s: %s" % (who, position(dai, "Door")))
    check(value(room.guest, "kit.net.get('door-open')") == 1, "the guest is told that it is open")


def cheat_checks(room, check):
    """A guest that jumps across the room is put back."""
    before = position(room.host, "PlayerB")
    value(room.guest, "node.setPos(scene.find('PlayerB'), 7, 0.5, 6)")
    room.walk(90)
    for dai, who in ((room.host, "host"), (room.guest, "guest")):
        check(math.dist(position(dai, "PlayerB"), before) < 0.2,
              "the jump is taken back on the %s: %s, was %s" % (who, position(dai, "PlayerB"), before))


def control_checks(room, check, port):
    """The gate must be able to turn red: no buffer on a lossy line stutters."""
    room.open(check, port, delay=0, loss=40)
    seen = measure(room, room.host, room.guest, "PlayerA", 0, BACK_AND_FORTH)
    report("control, no buffer", seen)
    check(not smooth(seen), "without a buffer the same measure reports stutter: %s" % seen)


def lobby_checks(room, check):
    """The room's own menu: H opens, J and the typed code join."""
    for dai in (room.host, room.guest):
        dai.ok("sim.start", project=room.project)
    room.walk(1, host_keys=["h"])
    code = value(room.host, "kit.net.code()")
    for key in ["j"] + list(code.lower()) + ["enter"]:
        room.walk(1, guest_keys=[key])
        room.walk(1)
    for _ in range(240):
        room.step()
        if value(room.guest, "kit.net.status()") == "joined":
            break
    check(value(room.guest, "kit.net.status()") == "joined", "typing the code %s joins" % code)


def coop_checks(host, guest, check, out_dir):
    project = os.path.join(out_dir, "CoopRoom")
    example_scene("coop_room").build(host, project)
    room = Room(host, guest, project)
    # Ports of its own per run: other test runs share the machine.
    port = 48000 + (os.getpid() % 1000) * 8
    room.open(check, port)
    stutter_checks(room, check)
    use_checks(room, check)
    cheat_checks(room, check)
    for dai in (host, guest):
        check(dai.ok("state.errors")["errors"] == [], "no script errors in the room")
        dai.ok("sim.stop")
    control_checks(room, check, port)
    for dai in (host, guest):
        dai.ok("sim.stop")
    lobby_checks(room, check)
    for dai in (host, guest):
        dai.ok("sim.stop")


if __name__ == "__main__":
    import sys
    import test_agent
    test_agent.DAI = os.path.abspath(os.environ.get("DAI", test_agent.DAI))
    sessions = test_agent.Dai(), test_agent.Dai()
    coop_checks(*sessions, test_agent.check, os.path.abspath(sys.argv[1]))
    for session in sessions:
        session.close()
    print("%d passed, %d failed" % (test_agent.passed, test_agent.failed))
    sys.exit(1 if test_agent.failed else 0)

"""The rides of the park turn through the whole film: their angle depends on the time of the film,
so that no cut makes them jump."""
import rides

# node, degrees a second
TURNS = (("Carousel", "y", -16.0), ("Wheel", "z", 8.0), ("SwingTop", "y", 45.0))
STEP = 0.5              # seconds between keys: a key must never be half a turn from the next


def tracks(start, seconds):
    """Keys of one shot that begins at `start` seconds of the film."""
    count = max(1, round(seconds / STEP))
    times = [seconds * k / count for k in range(count + 1)]

    def turn(target, axis, speed):
        points = ((t, speed * (start + t)) for t in times)
        keys = " ".join("%.2f:%s" % (t, "0,%.2f,0" % a if axis == "y" else "0,0,%.2f" % a) for t, a in points)
        return "  %s.transform.rotation ease=linear %s\n" % (target, keys)

    text = "".join(turn(*ride) for ride in TURNS)
    wheel_speed = dict((name, speed) for name, _, speed in TURNS)["Wheel"]
    return text + "".join(turn("Gondola%d" % n, "z", -wheel_speed) for n in range(rides.GONDOLAS))

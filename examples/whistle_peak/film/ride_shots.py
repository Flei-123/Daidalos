"""The shots on the rails: up the chain, over the top, the look at the passenger, down to the break."""
from film import camera, track, train, wreck

CLIMB = (30.0, 82.0)                    # metres of line the first car covers in each shot
CHAIN = (84.0, 90.0)                    # metres for the close look at the wheels on the chain
TOP = (226.0, 258.0)              # the descent towards the park
# The crane over the theatre that looks down the square and the lit street: from, to, at.
CRANE = ((11.0, 24.0, -99.0), (4.0, 15.0, -83.0), (0.0, 2.0, -30.0))
EYES = (146.0, 156.0)
DROP = (wreck.BREAK - 33.0, wreck.BREAK - wreck.LEAD - 0.5)


def run(span, seconds):
    """Metres of the first car at a second of a shot that covers `span`."""
    return lambda at: span[0] + (span[1] - span[0]) * at / seconds


def rider_at(front):
    return front - train.RIDER_CAR * train.SPACING


def climb(seconds):
    front = run(CLIMB, seconds)
    return (train.car_tracks(seconds, front)
            + camera.keys("cam.eye", seconds, lambda at: camera.beside(front(at) - 12 + 3 * at / seconds, right=7.0 - 6.0 * at / seconds,
                                                                       up=3.6 - 1.8 * at / seconds))
            + camera.keys("cam.target", seconds, lambda at: camera.beside(front(at) - 2, up=0.7))
            + "  cam.lens 30\n  cam.shake 0.012\n  cam.shake_rate 7\n")


def chain(seconds):
    """Low beside the wheels: the sleepers and the chain go by close."""
    front = run(CHAIN, seconds)
    return (train.car_tracks(seconds, front, step=0.1)
            + camera.keys("cam.eye", seconds, lambda at: camera.beside(front(at) + 0.8 - at * 0.7, right=-4.4, up=0.5), step=0.1)
            + camera.keys("cam.target", seconds, lambda at: camera.beside(front(at) - 1.9, up=-0.25), step=0.1)
            + "  cam.lens 36\n  cam.near 0.05\n  cam.shake 0.02\n  cam.shake_rate 9\n  env.exposure 1.7\n")


def top(seconds):
    """The park, lit, from a crane of its own; the train runs down towards it through the picture."""
    front = run(TOP, seconds)
    start, end, look = CRANE
    return (train.car_tracks(seconds, front)
            + camera.keys("cam.eye", seconds, lambda at: camera.between(start, end, at / seconds))
            + "  cam.target %.2f,%.2f,%.2f\n  cam.lens 26 32\n  cam.shake 0.004\n  env.exposure 1.8\n" % look)


def eyes(seconds):
    front = run(EYES, seconds)
    return (train.car_tracks(seconds, front, step=0.1)
            + camera.keys("cam.eye", seconds, lambda at: camera.beside(rider_at(front(at)) - 2.15 + 0.3 * at / seconds,
                                                                       right=0.18, up=1.38), step=0.1)
            + camera.keys("cam.target", seconds, lambda at: camera.beside(rider_at(front(at)) - 0.7, up=0.78), step=0.1)
            + "  cam.lens 50\n  cam.near 0.05\n  cam.focus @Rider\n  env.exposure 1.5\n")


def drop(seconds):
    front = run(DROP, seconds)
    post = camera.beside(wreck.BREAK + 1.5, right=-2.6, up=0.5)
    return (train.car_tracks(seconds, front, step=0.1)
            + "  cam.eye %.2f,%.2f,%.2f\n" % tuple(post)
            + camera.keys("cam.target", seconds, lambda at: track.point(front(at) - 1.5), step=0.1)
            + "  cam.lens 28\n  cam.shake 0.035\n  cam.shake_rate 11\n")

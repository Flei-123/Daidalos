"""The shots on the rails: up the chain, over the top, the look at the passenger, down to the break."""
from film import camera, ride_lights, track, train, wreck

CLIMB = (30.0, 82.0)                    # metres of line the first car covers in each shot
CHAIN = (84.0, 90.0)                    # metres for the close look at the wheels on the chain
TOP = (222.0, 272.0)              # the descent towards the park
# The crane beside the theatre: carousel, chair swing and big wheel stand one behind the other. From, to, at.
CRANE = ((-24.0, 27.0, -82.0), (-14.0, 18.0, -73.0), (20.0, 5.0, -38.0))
EYES = (146.0, 156.0)
DROP = (wreck.BREAK - 46.0, wreck.BREAK - wreck.LEAD - 0.5)


def run(span, seconds):
    """Metres of the first car at a second of a shot that covers `span`."""
    return lambda at: span[0] + (span[1] - span[0]) * at / seconds


def rider_at(front):
    return front - train.RIDER_CAR * train.SPACING


def climb(seconds):
    """Just ahead of the train, looking back down the hill: the lit park and its rides stand behind it."""
    front = run(CLIMB, seconds)
    return (train.car_tracks(seconds, front)
            + camera.keys("cam.eye", seconds, lambda at: camera.beside(front(at) + 6.5 - 2.5 * at / seconds,
                                                                       right=6.5 - 2.0 * at / seconds, up=1.3 - 0.7 * at / seconds))
            + camera.keys("cam.target", seconds, lambda at: camera.beside(front(at) - 2.5, up=2.0))
            + ride_lights.lit_tracks(seconds, lambda at: camera.beside(front(at) + 2.0, right=3.0, up=2.6),
                                     lambda at: camera.beside(front(at) - 4.0, right=-2.0, up=2.0))
            + "  cam.lens 27\n  cam.near 0.05\n  cam.shake 0.014\n  cam.shake_rate 7\n  env.exposure 1.8\n"
            + "  RiderCase.transform.rotation 0,143,0\n")


def chain(seconds):
    """Low beside the wheels: the sleepers and the chain go by close."""
    front = run(CHAIN, seconds)
    return (train.car_tracks(seconds, front, step=0.1)
            + camera.keys("cam.eye", seconds, lambda at: camera.beside(front(at) + 0.8 - at * 0.7, right=-4.4, up=0.5), step=0.1)
            + camera.keys("cam.target", seconds, lambda at: camera.beside(front(at) - 1.9, up=-0.25), step=0.1)
            + ride_lights.lit_tracks(seconds, lambda at: camera.beside(front(at) - 1.0, right=-2.6, up=1.7),
                                     lambda at: camera.beside(front(at) - 4.5, right=1.6, up=2.0))
            + "  cam.lens 36\n  cam.near 0.05\n  cam.shake 0.02\n  cam.shake_rate 9\n  env.exposure 1.7\n")


def top(seconds):
    """The park, lit, from a crane of its own; the train runs down towards it through the picture."""
    front = run(TOP, seconds)
    start, end, look = CRANE
    return (train.car_tracks(seconds, front)
            + camera.keys("cam.eye", seconds, lambda at: camera.between(start, end, at / seconds))
            + "  cam.target %.2f,%.2f,%.2f\n  cam.lens 21 26\n  cam.shake 0.004\n  env.exposure 1.8\n" % look)


def eyes(seconds):
    front = run(EYES, seconds)
    return (train.car_tracks(seconds, front, step=0.1)
            + camera.keys("cam.eye", seconds, lambda at: camera.beside(rider_at(front(at)) - 2.15 + 0.3 * at / seconds,
                                                                       right=0.18, up=1.38), step=0.1)
            + camera.keys("cam.target", seconds, lambda at: camera.beside(rider_at(front(at)) - 0.7, up=1.02), step=0.1)
            + ride_lights.lit_tracks(seconds, lambda at: camera.beside(rider_at(front(at)) - 2.0, right=1.3, up=2.0),
                                     lambda at: camera.beside(rider_at(front(at)) + 0.6, right=-1.2, up=2.1))
            + "  cam.lens 46\n  cam.near 0.05\n  cam.focus @Rider\n  env.exposure 1.5\n")


def drop(seconds):
    """Close beside the train on the lake side and a little slower: it pulls ahead over the lit park."""
    front = run(DROP, seconds)
    beside_train = lambda at: front(at) - 1.0 - 6.0 * at / seconds
    return (train.car_tracks(seconds, front, step=0.1)
            + camera.keys("cam.eye", seconds, lambda at: camera.beside(beside_train(at), right=5.2, up=1.5), step=0.1)
            + camera.keys("cam.target", seconds, lambda at: camera.beside(front(at) - 2.5, right=-2.0, up=-0.2), step=0.1)
            + ride_lights.lit_tracks(seconds, lambda at: camera.beside(front(at) + 1.0, right=3.0, up=2.0),
                                     lambda at: camera.beside(front(at) - 4.0, right=-2.0, up=2.0))
            + "  cam.lens 24 20\n  cam.shake 0.025 %.2f:0.08\n  cam.shake_rate 12\n  env.exposure 1.7\n" % seconds)

"""The shots on the rails: up the chain, over the top, the look at the passenger, down to the break."""
from film import camera, track, train, wreck

CLIMB = (30.0, 82.0)                    # metres of line the first car covers in each shot
TOP = (112.0, 142.0)
EYES = (146.0, 156.0)
DROP = (wreck.BREAK - 30.0, wreck.BREAK - 1.0)
PARK_MIDDLE = (-6.0, 0.0, -22.0)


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


def top(seconds):
    front = run(TOP, seconds)
    look = lambda at: camera.between(camera.beside(front(at), up=0.5), PARK_MIDDLE, min(1.0, 0.45 + 0.55 * at / seconds))
    return (train.car_tracks(seconds, front)
            + camera.keys("cam.eye", seconds, lambda at: camera.beside(front(at) - 10.5, right=1.4, up=3.4 + 1.2 * at / seconds))
            + camera.keys("cam.target", seconds, look)
            + "  cam.lens 30 44\n  cam.shake 0.008\n  env.exposure 1.5\n")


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

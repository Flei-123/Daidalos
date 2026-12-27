"""Three cars and the passenger: an old television with Tilly on it."""
from greybox import TEAL, WARM, WOOD
from film import track

CARS = 3
SPACING = 2.9           # metres of track from one car to the next
RIDE_HEIGHT = -0.1      # a car's middle below the line, as place_lake sets the one in the game
SIZE = [1.25, 0.7, 2.45]
RIDER_CAR = 1
RIDER_SEAT = [0, 0.95, 0.55]            # above the car's middle, on a crate: high enough to show over the backrest
RIDER_TURN = 0                          # the screen looks back along the train, at the camera behind


def car_place(front, number):
    """Position and rotation of car `number` when the first one is at `front` metres."""
    metres = front - number * SPACING
    x, y, z = track.point(metres)
    return [x, y + RIDE_HEIGHT, z], track.rotation(metres)


CRASH_SPRAY = 20


def add_cars(place, front, motion="static", scripts=()):
    """`scripts`: one behaviour per car, for a train that moves by itself."""
    for number in range(CARS):
        position, rotation = car_place(front, number)
        more = {"script": scripts[number]} if scripts else {}
        props = dict(place.HIDDEN, **({"rigidbody.enabled": 0} if motion == "static" else {}))
        place.block("Car%d" % number, SIZE, position, TEAL, motion=motion, rotation=rotation, props=props, **more)
        place.dress("Car%d" % number, "park_kit/coaster_car")
        # sparks on rails, and the snow of the road where it lands (docs/TOUCH.md)
        place.order("scene.set", project=place.project, scene=place.scene, node="Car%d" % number,
                    props={"touch.material": "metal", "touch.effect": CRASH_SPRAY})


def add_rider(place):
    """Sits in the second car and rides along with it."""
    place.ornament("RiderCrate", [0.5, 0.34, 0.4], [0, RIDER_SEAT[1] - 0.48, RIDER_SEAT[2]], WOOD,
                   parent="Car%d" % RIDER_CAR, props={"material": "timber.daimat"})
    place.television("Rider", RIDER_SEAT, turn=RIDER_TURN, parent="Car%d" % RIDER_CAR)
    place.add("RiderGlow", kind="light", parent="Car%d" % RIDER_CAR, position=[0.6, 1.3, 1.7], intensity=1.4, range=3.5,
              props={"light.color": WARM})


def car_tracks(seconds, front_at, step=0.2):
    """Film tracks that run the train; `front_at(second)` gives the metres of the first car."""
    keys = {(number, what): [] for number in range(CARS) for what in ("position", "rotation")}
    steps = int(round(seconds / step))
    for k in range(steps + 1):
        at = seconds * k / steps
        for number in range(CARS):
            for what, value in zip(("position", "rotation"), car_place(front_at(at), number)):
                keys[number, what].append("%.2f:%.2f,%.2f,%.2f" % (at, *value))
    return "".join("  Car%d.transform.%s ease=linear %s\n" % (number, what, " ".join(values))
                   for (number, what), values in keys.items())

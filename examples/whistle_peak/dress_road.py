"""What stands along the road, the front of the park and its ticket booth."""
from dressing import KIT
from greybox import WARM

HERE_ENDS = 72
LANE = 3.0               # half the width of the road; the drifts lie on its edge


WORN = ((-1, 1), (1, 3))          # stretches of the fence that have lost boards: side, number from the gate on


def dress_road(park, gate):
    shelter_and_road(park)
    front(park, gate)
    # One lamp has outlived the winters, beside the bench with the key. The others wait for the gate.
    for name, x, z in (("BusLamp", -4.0, 47.4), ("RoadLamp", 7.0, 43.6)):
        park.model(name, KIT + "lamp_post", [x, 0, z], turn=90, part="lamp_post,snow.daimat")
    park.model("BusLampGlass", KIT + "lamp_post", [-4.0, 0, 47.4], turn=90, part="bulb", props={"material": "bulb.daimat"})
    park.lamp("BusLampLight", [-4.0, 2.55, 47.8], 5, 13, light_flicker=0.25)
    park.mark("RoadLights", [7.0, 2.6, 43.6], "lamps.js{flag=gate}")
    park.lit("RoadLights", "lamp_post", [0, -2.6, 0], turn=90)
    park.add("RoadLightsLamp", kind="light", position=[0, 0, 0.4], intensity=8, range=14, parent="RoadLights",
             props={"light.color": WARM})


def shelter_and_road(park):
    park.model("Shelter", KIT + "bus_shelter", [-6.5, 0, 50])
    for side in (-1, 1):
        for i in range(14):
            z = 32.5 + i * 3.1
            park.model("Bank%d_%d" % (side, i), KIT + "snow_bank", [side * (13.3 + 0.9 * (i * 5 % 4)), -0.12 - 0.09 * (i * 3 % 4), z],
                       turn=side * 90 + 180 * (i % 2) + 17 * (i * 5 % 5 - 2), scale=1.2 + 0.2 * (i * 7 % 5))
        for i in range(11):
            park.model("Verge%d_%d" % (side, i), KIT + "snow_drift", [side * (LANE + 0.35 + 0.1 * (i * 5 % 3)), -0.10, 34 + i * 3.7],
                       turn=90 + 180 * (i % 2), scale=0.9 + 0.1 * (i * 5 % 4))
    park.model("RoadEnd", KIT + "palisade_red", [-1.5, -0.4, HERE_ENDS - 0.5], turn=180, scale=0.42)
    park.model("RoadEnd2", KIT + "palisade_red", [1.5, -0.4, HERE_ENDS - 0.5], turn=180, scale=0.42)
    park.model("NoticeBoard", KIT + "poster_board", [8.6, 0, 47.2], turn=-32)
    for name, recipe, along in (("NoticeWinter", "poster_winter", -0.42), ("NoticeCoaster", "poster_coaster", 0.42)):
        park.model(name, KIT + recipe, [8.6 + along * 0.848 - 0.013, 1.02, 47.2 + along * 0.53 + 0.02], turn=-32)
    park.model("RoadSpeakers", KIT + "loudspeakers", [-9.2, 0, 34.5], turn=25)
    park.model("Sledge", KIT + "sledge", [-8.9, 0, 48.6], turn=205)


def front(park, gate):
    for side in (-1, 1):
        for i in range(4):
            park.model("Fence%d_%d" % (side, i), KIT + ("palisade_red_worn" if (side, i) in WORN else "palisade_red"), [side * (4.45 + i * 2.95), 0, gate + 0.17])
        park.model("Tower%d" % side, KIT + "gate_tower", [side * 3.2, 0, gate])
    park.model("Arch", KIT + "gate_sign", [0, 4.15, gate + 0.9], part="gate_sign,snow.daimat")
    park.dress("ParkGate", KIT + "park_gate", down=1.4)
    park.dress("BoothKey", KIT + "brass_key", scale=1.3)
    park.dress("GateLever", KIT + "gate_lever")
    park.dress("BoothDoor", KIT + "office_door", down=1.1, scale=1.0)
    park.model("Booth", KIT + "ticket_booth", [6.9, 0, gate + 2])
    park.model("ArchIce", KIT + "icicles_a", [0, 4.55, gate + 0.86], scale=1.5)
    for side in (-1, 1):
        park.model("ArchIce%d" % side, KIT + "icicles_b", [side * 3.0, 4.35, gate + 0.86], scale=1.1)
    park.model("GateBin", KIT + "waste_bin", [4.4, 0, gate + 1.0], turn=-12)
    park.model("GateBench", KIT + "park_bench", [-6.8, 0, gate + 1.1])


def front_lights(park, gate):
    """The bulbs of the arch, and two lamps for all the light they give."""
    park.mark("ArchLights", [0, 4.15, gate + 0.9], "lamps.js{flag=gate}")
    park.lit("ArchLights", "gate_sign", [0, 0, 0])
    for side in (-1, 1):
        park.add("ArchLight%d" % side, kind="light", position=[side * 2.4, 0.2, 1.7], intensity=7, range=12, parent="ArchLights",
                 props={"light.color": WARM})
    park.add("BoothSignLight", kind="light", position=[6.9, -0.75, 3.3], intensity=2.5, range=6, parent="ArchLights",
             props={"light.color": WARM})

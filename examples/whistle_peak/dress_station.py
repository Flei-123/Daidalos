"""Below and behind the park: the service tunnel, the hall of the station, the broadcast room."""
from dressing import INSIDE, KIT, panelling

PIPE = 4.0                      # length of the model pipe_run


def pipes(station, name, start, count, step, turn):
    """`count` pieces of piping one after the other, `step` metres apart as [x, z]."""
    for i in range(count):
        station.model("%sPipes%d" % (name, i), KIT + "pipe_run", [start[0] + step[0] * i, 0, start[1] + step[1] * i], turn)


def dress_tunnel(station, half, bend, east):
    """`half`: of its width. `bend`: z of the wall it runs against, `east`: where it ends."""
    pipes(station, "West", [-half + INSIDE, 5.6], 4, [0, -PIPE], 90)
    pipes(station, "WestFar", [-half + INSIDE, -24.6], 2, [0, -PIPE], 90)
    pipes(station, "WestEnd", [-half + INSIDE, -41.6], 4, [0, -PIPE], 90)
    pipes(station, "Bend", [2.4, bend + INSIDE], 1, [PIPE, 0], 0)
    pipes(station, "BendEast", [11.0, bend + INSIDE], 6, [PIPE, 0], 0)
    for name, position in (("A", [0, 2.76, -4]), ("B", [0, 2.76, -26]), ("C", [0, 2.76, -46]), ("D", [18, 2.76, bend + half]), ("E", [30, 2.76, bend + half])):
        station.model("Cage" + name, KIT + "cage_lamp", position, scale=1.25)
    station.dress("BulkheadDoor", KIT + "bulkhead", down=1.1)
    station.dress("TuneGate", KIT + "bulkhead", down=1.1, turn=90, scale=1.1)
    station.dress("ServiceLock", KIT + "whistle_lock", turn=-90)
    station.dress("Crates", KIT + "barrel_and_crate_dry", down=0.55, turn=80, scale=0.8)
    station.model("ServiceTune", KIT + "poster_tune", [4.5, 1.2, bend + INSIDE + 0.02], scale=0.95)
    for i, (recipe, x, z, turn) in enumerate((("breaker_box", half - INSIDE, -8.4, 0), ("breaker_box", half - INSIDE, -30.2, 0),
                                              ("breaker_box", half - INSIDE, -50.5, 0))):
        station.model("Switches%d" % i, KIT + recipe, [x, 0.7, z], turn, 0.8)
    for i, (poster, z) in enumerate((("poster_winter", -12.6), ("poster_coaster", -36.5))):
        station.model("TunnelPoster%d" % i, KIT + poster, [half - INSIDE - 0.02, 1.1, z], turn=-90, tilt=(-5, 4)[i])
    station.model("PipeRoomPump", KIT + "generator", [-4.6, 0.67, -37.3], turn=0, scale=0.9)
    pipes(station, "PumpRoom", [-4.3, -38.4 + INSIDE], 1, [0, 0], 0)
    station.dress("StaffTable", KIT + "sewing_table", down=0.4, scale=0.53)
    station.model("NookThings", KIT + "barrel_and_crate_dry", [16.4, 0, -53.9], turn=-60, scale=0.8)


def dress_hall(station, west, east, north, south, bend):
    panelling(station, "HallNorth", [west, north + INSIDE], [east, north + INSIDE], 0, gaps=[(14, 15.6)])
    panelling(station, "HallSouth", [east, south - INSIDE], [west, south - INSIDE], 180)
    panelling(station, "HallWest", [west + INSIDE, south], [west + INSIDE, north], 90, gaps=[(south - bend - 3.2, south - bend)])
    panelling(station, "HallEast", [east - INSIDE, north], [east - INSIDE, south], -90, gaps=[(12, 13.4)])
    for i in range(2):
        station.dress("HallBench%d" % i, KIT + "station_bench", down=0.45, turn=180 * i)
    station.dress("Clock", KIT + "station_clock")
    station.model("Departures", KIT + "departures", [39.5, 3.1, north + INSIDE + 0.06])
    station.model("HallSouvenirs", KIT + "sign_souvenirs_dry", [40, 2.8, south - INSIDE - 0.02], turn=180, scale=0.9)
    station.model("HallDesk", KIT + "ticket_desk", [40, 0, south - 1.3], turn=180)
    station.model("HallGoods", KIT + "display_souvenirs", [40, 1.32, south - 0.6], turn=180)
    station.model("HallChandelier", KIT + "chandelier", [44, 3.35, -57])
    for i, (poster, x) in enumerate((("poster_coaster", 46.2), ("poster_winter", 51.0), ("poster_dance", 52.2))):
        station.model("HallPoster%d" % i, KIT + poster, [x, 1.5, north + INSIDE + 0.03], scale=1.5, tilt=(0, 3, 0)[i])
    for i, (recipe, x, z, turn) in enumerate((("waste_bin_dry", 46.6, -62, 0), ("left_behind_dry", 41.6, -52.0, 30), ("rope_stand", 38.4, -51.4, 90),
                                              ("rope_stand", 42.6, -50.6, 90), ("barrel_and_crate_dry", 52.6, -49.4, 160), ("costume_rack", 36.4, -48.7, 0))):
        station.model("HallThing%d" % i, KIT + recipe, [x, 0, z], turn)
    station.model("TV1Stand", KIT + "tv_stand_dry", [36, 0.48, north + 0.6], turn=20)
    station.dress("StaffDesk", KIT + "sewing_table", down=0.4, turn=-90, scale=0.8)
    station.model("StaffShelf", KIT + "mask_shelf", [east + 2.6, 0, -56.0], scale=0.85)


def dress_studio(station, west, east, north, south):
    station.dress("StudioDoor", KIT + "office_door", down=1.1, scale=1.05)
    station.dress("Console", KIT + "mixing_desk", down=0.45)
    station.dress("Microphone", KIT + "microphone", down=0.2)
    station.model("Screens", KIT + "screen_rack", [west + 0.7, 0, north + 4.1], turn=90)
    station.model("StudioChair", KIT + "park_bench_dry", [49, 0, north + 4.4], turn=180, scale=0.9)
    panelling(station, "StudioWestSide", [west + INSIDE, south], [west + INSIDE, north], 90, gaps=[(3.6, 7.6)])
    panelling(station, "Studio", [east - INSIDE, north], [east - INSIDE, south], -90)
    panelling(station, "StudioSouthSide", [east, south - INSIDE], [west, south - INSIDE], 180, gaps=[(east - west - 7.7, east - west - 5.9)])
    for i, (recipe, x, z, turn, scale) in enumerate((("mask_shelf", east - 0.45, north + 6.4, -90, 0.9), ("costume_rack", west + 1.9, south - 0.6, 0, 1.0))):
        station.model("StudioThing%d" % i, KIT + recipe, [x, 0, z], turn, scale)

"""What the four places sound like: a looping bed per scene and the small things that
happen now and then. scripts/mood.js decides when they play. All CC0 recordings (FSD50K).

A line is: the clip's number, `at` in the sound, `start` in the clip, length, gain in
dB, and what differs from a plain cut.
"""
import recordings

SOFT = {"fade": (1.5, 1.5)}
# The first and last line of a loop must not fade at its ends: the engine crosses them
# over, a fade would be a hole in every turn.
OPENS, CLOSES = {"fade": (0.01, 1.5)}, {"fade": (1.5, 0.01)}
# Events are all normalised to the same peak, so these volumes alone set the mix:
# notes and voices play at 1.0, the beds stay far below them.
BED_VOLUME = 0.13
VARIED = {"pitch_random": 0.07, "volume_random": 0.2}

# name: (seconds of the loop, lines). The lines overlap so that the loop never drops out.
BEDS = {
    # wind across the valley
    "bed_valley": (20.0, [(113173, 0.0, 0.0, 11.0, 0, OPENS), (113176, 9.5, 0.0, 7.5, -1, SOFT),
                          (113173, 15.5, 2.0, 4.6, 0, CLOSES)]),
    # an empty old building: air that hardly moves
    "bed_theatre": (16.0, [(362431, 0.0, 0.2, 16.1, 0, {"filter": "lowpass", "cutoff": 1600})]),
    # ventilation in a tunnel, with a far wind as its drone
    "bed_station": (24.0, [(372548, 0.0, 0.5, 24.1, 0, {"filter": "lowpass", "cutoff": 900}),
                           (113173, 0.0, 0.0, 11.0, -10, {"filter": "lowpass", "cutoff": 220, "fade": (0.01, 2.5)}),
                           (113176, 10.0, 0.0, 7.5, -10, {"filter": "lowpass", "cutoff": 220, "fade": (2.5, 2.5)}),
                           (113173, 16.0, 2.0, 8.1, -10, {"filter": "lowpass", "cutoff": 220, "fade": (2.5, 0.01)})]),
}
# name: (seconds, volume, reverb, lines)
ACCENTS = {
    "gust": (6.0, 0.2, 0.15, [(182904, 0.0, 0.3, 6.0, 0, {"fade": (2.0, 2.5)})]),
    "creak_wood": (2.6, 0.16, 0.35, [(95264, 0.0, 8.0, 2.4, 0, {"fade": (0.1, 0.5)})]),
    "creak_metal": (3.2, 0.11, 0.45, [(399453, 0.0, 0.0, 3.2, 0, {"filter": "lowpass", "cutoff": 3000,
                                                                "fade": (0.3, 0.8)})]),
    # no CC0 recording of a slide: deep snow, slowed down and muffled, is snow moving all the same
    "snow_slide": (4.0, 0.18, 0.4, [(379212, 0.0, 1.4, 4.0, 0, {"freq": 0.55, "filter": "lowpass", "cutoff": 800,
                                                              "fade": (1.2, 2.0)})]),
    "lapping": (3.5, 0.24, 0.15, [(364694, 0.0, 7.0, 3.5, 0, {"fade": (0.8, 1.2)}),
                                  (262635, 1.1, 0.0, 1.1, -14, {})]),
    "settle": (1.6, 0.15, 0.5, [(164494, 0.0, 0.8, 1.4, 0, {"freq": 0.8})]),
    "pipe_tick": (0.6, 0.1, 0.5, [(104370, 0.0, 1.98, 0.35, 0, {"freq": 1.3, "fade": (0.005, 0.2)})]),
    "drip": (1.0, 0.14, 0.55, [(422872, 0.0, 2.4, 0.8, 0, {"fade": (0.005, 0.3)})]),
}


def layers_of(place, lines):
    return [recordings.layer(recordings.clip(place, number), at, start, length, gain, **more)
            for number, at, start, length, gain, more in lines]


# the beds have their own bus under the effects, so a chase and a pause can push them back
BUS = {"name": "ambience", "parent": "sfx"}
STATES = (
    {"name": "chase", "fade": 0.6, "buses": {"ambience": {"volume": 0.45, "lowpass": 2500}}},
    {"name": "pause", "fade": 0.3, "buses": {"sfx": {"volume": 0.35, "lowpass": 900}}},
)


def add_sounds(place):
    place.order("sound.declare", project=place.project, list="buses", entry=BUS)
    for state in STATES:
        place.order("sound.declare", project=place.project, list="states", entry=state)
    for name, (duration, lines) in BEDS.items():
        recordings.build(place, name, duration, layers_of(place, lines), reverb=0.1, loop=True,
                         event={"volume": BED_VOLUME, "bus": BUS["name"]})
    for name, (duration, volume, reverb, lines) in ACCENTS.items():
        recordings.build(place, name, duration, layers_of(place, lines), reverb=reverb,
                         event=dict(VARIED, volume=volume))

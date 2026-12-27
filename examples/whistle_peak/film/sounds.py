"""The effects of the film, cut from CC0 recordings; the whistles are the game's own.

A cue is one passage of the film. Each line of it: the clip's number, `at` in the
cue, `start` in the clip, length, gain in dB, and what differs from a plain cut.
"""
import recordings

SOFT = {"fade": (0.6, 0.9)}
# Close recordings carry far more treble than a mix with music bears; a layer's own filter wins.
TOP_CUT = {"filter": "lowpass", "cutoff": 6000}

CUES = {
    # wind in the empty park, a lamp sputtering on
    "wake": (5.0, [(407010, 0.0, 0.5, 5.0, -8, SOFT), (396240, 1.0, 0.0, 0.5, -16, {})]),
    # gusts against the fronts, the old gate
    "street": (5.0, [(182904, 0.0, 0.3, 5.0, -6, SOFT), (394673, 1.2, 0.0, 2.6, -7, {})]),
    # the car engages, then the lift chain ratchets it up
    "climb": (7.5, [(19345, 0.0, 0.0, 2.2, -5, {}), (171510, 0.3, 1.5, 7.2, -4, {"fade": (0.3, 0.8)})]),
    "top": (5.0, [(407011, 0.0, 1.0, 5.0, -5, SOFT), (266525, 0.4, 2.0, 4.4, -9, SOFT)]),
    "eyes": (2.5, [(93782, 0.5, 0.0, 2.0, -12, {})]),
    "drop": (3.2, [(417660, 0.0, 4.0, 3.2, -3, {"fade": (0.5, 0.2)}), (182904, 0.0, 2.0, 3.0, -8, SOFT)]),
    # wood and steel give way
    "snap": (1.8, [(164472, 0.0, 0.0, 0.9, 0, {"freq": 0.6}), (340495, 0.06, 0.0, 1.7, -5, {}),
                   (400866, 0.3, 0.0, 1.3, -9, {})]),
    # a tube set comes on: the sputter of the lamp recording, cut short
    "switch_on": (0.5, [(396240, 0.0, 0.3, 0.35, -4, {"fade": (0.01, 0.2)})]),
    "sparks": (2.0, [(396240, 0.0, 0.3, 2.0, -6, {})]),
    "fall": (3.6, [(172407, 0.0, 0.0, 3.6, -3, {"freq": 0.8, "fade": (0.2, 0.2)}),
                   (95067, 0.6, 3.0, 2.9, -10, {"fade": (0.8, 0.1)})]),
    "crash": (3.0, [(340493, 0.0, 0.0, 2.2, -3, {}), (104003, 0.0, 0.0, 2.5, -4, {}), (388329, 0.0, 0.0, 3.0, -5, {}),
                    (389804, 0.15, 0.0, 1.0, -9, {}), (340494, 0.55, 0.0, 1.6, -8, {})]),
    "thud": (3.0, [(149966, 0.0, 0.0, 3.0, 0, {})]),
    # one bed for the whole fire: crackle on top, the roar far below
    "fire": (6.2, [(394754, 0.0, 6.0, 6.2, -2, {"fade": (0.4, 1.6)}),
                   (387924, 0.0, 2.0, 6.2, -16, {"filter": "lowpass", "cutoff": 900, "fade": (0.8, 1.6)}),
                   (422850, 1.6, 0.0, 2.4, -8, {})]),
}


def add_sounds(place):
    for name, (duration, lines) in CUES.items():
        layers = [recordings.layer(recordings.clip(place, number), at, start, length, gain, **{**TOP_CUT, **more})
                  for number, at, start, length, gain, more in lines]
        recordings.build(place, name, duration, layers)

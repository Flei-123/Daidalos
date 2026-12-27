"""The effects of the film's ride and crash; the whistles are the game's own."""


def noise(duration, cutoff, kind="highpass", decay=None, mix=0.2, gain=0, attack=0.002, sustain=0.0):
    return {"duration": duration, "tail": 0.6, "peak": -3,
            "layers": [{"source": "white", "filter": kind, "cutoff": cutoff, "attack": attack,
                        "decay": decay or duration, "sustain": sustain, "gain": gain}],
            "fx": [{"type": "reverb", "decay": 1.4, "mix": mix}]}


RECIPES = {"chain": noise(2.4, 900, "bandpass", sustain=0.7, gain=-10),
           "sparks": noise(2.0, 3200, "bandpass", sustain=0.5, gain=-12),
           "fire": noise(2.6, 700, "lowpass", sustain=0.8, gain=-8, attack=0.4)}
TEMPLATES = {"rush": {"template": "whoosh", "length": 2.5, "size": 2},
             "snap": {"template": "impact", "size": 1.2, "tone": 0.9},
             "crash": {"template": "impact", "size": 2.4, "tone": 0.4},
             "thud": {"template": "impact", "size": 1.4, "tone": 0.2}}


def add_sounds(place):
    for name, recipe in RECIPES.items():
        place.order("sound.build", project=place.project, name=name, recipe=recipe)
    for name, options in TEMPLATES.items():
        place.order("sound.build", project=place.project, name=name, **options)

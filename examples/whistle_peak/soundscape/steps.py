"""The player's steps, one switch event over the touch materials (kit.firstPerson, `steps: "step"`)."""
import recordings

# material: (FSD50K clip, start of one step in it, seconds, volume)
STEPS = {
    "snow": (420552, 0.62, 0.45, 0.3),
    "wood": (405114, 0.07, 0.45, 0.25),
    "stone": (166509, 0.0, 0.45, 0.2),
    "earth": (422854, 1.74, 0.45, 0.25),
    "metal": (421134, 0.0, 0.4, 0.18),
}
# one take per material: without the variation every stride would sound the same
VARIED = {"pitch_random": 0.09, "volume_random": 0.25}


def add_sounds(place):
    for material, (number, start, length, volume) in STEPS.items():
        step = recordings.layer(recordings.clip(place, number), start=start, length=length, fade=(0.005, 0.1))
        recordings.build(place, "step_" + material, length, [step], reverb=0.08,
                         event=dict(VARIED, volume=volume))
    cases = {material: "step_" + material for material in STEPS}
    place.order("sound.declare", project=place.project,
                entry={"name": "step", "switch": {"group": "surface", "default": "wood", "cases": cases}})

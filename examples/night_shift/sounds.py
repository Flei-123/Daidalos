"""What the film is heard with: beds that lie under a place, single sounds on a cut, a dark pad.

Cut from CC0 recordings (docs/SOUND.md). The names are those of the `sound` lines of night_shift.film; the beds are as
long as the shots they lie under."""
import os

import recordings
from recordings import clip, layer
from stage import HERE

SCORE = "night_shift.score"
WIND, SEA, SPRAY, RAIN = 256862, 425074, 82270, 392830
THUNDER, THUNDER_ROLL = 394071, 399326
HUM, GENERATOR, SPIN_DOWN, SWITCH = 394731, 406110, 186938, 249931
ANVIL, KETTLEDRUM, ICE, GLASS = 386116, 369394, 329744, 203372
DROPS, SQUELCH, GURGLE, CREAK = 434570, 172892, 411761, 172407


def through_walls(cutoff):
    return {"filter": "lowpass", "cutoff": cutoff}


def storm(stage):
    def outside(name, seconds, gain):
        fade = (0.02, 0.25)
        recordings.build(stage, name, seconds, [
            layer(clip(stage, WIND), start=3, length=seconds, gain=gain - 7, fade=fade),
            layer(clip(stage, SEA), start=0.4, length=seconds, gain=gain + 6, fade=fade),
            layer(clip(stage, SPRAY), start=7, length=seconds, gain=gain - 1, fade=fade),
            layer(clip(stage, RAIN), start=17, length=seconds, gain=gain, fade=fade)], 0.03, -5)

    def inside(name, seconds, start, fade):
        recordings.build(stage, name, seconds, [
            layer(clip(stage, WIND), start=start, length=seconds, gain=-4, fade=fade, **through_walls(480)),
            layer(clip(stage, SPRAY), start=start, length=seconds, gain=-2, fade=fade, **through_walls(260))], 0.25, -11)

    outside("storm_open", 5.5, 0)
    outside("storm_end", 6.5, -2)
    inside("storm_inside", 20, 1.5, (0.1, 0.5))
    inside("storm_inside_dark", 8.6, 9, (2.5, 0.1))


def pump(stage):
    """Runs from the first picture inside until the power goes, then spins down."""
    motor, hum = clip(stage, GENERATOR), clip(stage, HUM)
    turns = [layer(motor, at=3.6 * i, start=1.2, length=4.0, gain=-3, fade=(0.4, 0.4), freq=0.8, **through_walls(700)) for i in range(6)]
    recordings.build(stage, "pump_runs", 19.9, turns + [
        layer(hum, at=9.6 * i, start=10.4, length=10.3, gain=-9, fade=(0.5, 0.5), freq=0.75, **through_walls(420)) for i in range(2)], 0.15, -12)
    recordings.build(stage, "pump_dies", 2.4, [layer(clip(stage, SPIN_DOWN), length=2.4, freq=0.8, fade=(0.01, 1.1), **through_walls(1100))], 0.3, -9)
    recordings.build(stage, "breaker", 1.2, [
        layer(clip(stage, ANVIL), length=0.5, freq=0.42, gain=-8, fade=(0.001, 0.3), **through_walls(1800)),
        layer(clip(stage, SWITCH), start=0.45, length=0.6, gain=14, fade=(0.005, 0.2))], 0.35, -7)


def riser(stage):
    glass, ice, drum = clip(stage, GLASS), clip(stage, ICE), clip(stage, KETTLEDRUM)
    recordings.build(stage, "slime_creeps", 3.5, [
        layer(clip(stage, SQUELCH), length=3.5, freq=0.55, gain=6, fade=(0.1, 0.5)),
        layer(clip(stage, GURGLE), start=8, length=3.5, freq=0.45, gain=-6, fade=(0.3, 0.6), **through_walls(900))], 0.25, -9)
    recordings.build(stage, "blow", 2.6, [
        layer(drum, length=2.4, freq=0.5, gain=0, fade=(0.001, 1.2)),
        layer(clip(stage, ANVIL), length=1.0, freq=0.3, gain=-6, fade=(0.001, 0.6)),
        layer(ice, start=6.45, length=0.5, gain=4, fade=(0.001, 0.2))], 0.3, -2)
    recordings.build(stage, "cracks_run", 1.8, [
        layer(ice, start=4.95, length=1.6, gain=8, fade=(0.002, 0.3)),
        layer(glass, at=0.02, length=0.7, gain=2, freq=0.8, fade=(0.001, 0.3))], 0.25, -4)


def small(stage):
    drops = clip(stage, DROPS)
    recordings.build(stage, "drip", 0.6, [layer(drops, start=2.15, length=0.4, gain=0, fade=(0.002, 0.15))], 0.45, -14)
    recordings.build(stage, "drip_low", 0.6, [layer(drops, start=3.25, length=0.45, freq=0.8, fade=(0.002, 0.15))], 0.45, -14)
    recordings.build(stage, "steel_groans", 5, [
        layer(clip(stage, CREAK), length=5, freq=0.6, fade=(0.3, 1.2), **through_walls(1300))], 0.4, -10)


def thunder(stage):
    near, roll = clip(stage, THUNDER), clip(stage, THUNDER_ROLL)
    recordings.build(stage, "thunder_near", 6, [layer(near, start=2.3, length=6, fade=(0.002, 2.5))], 0.1, -2)
    recordings.build(stage, "thunder_inside", 5, [layer(near, start=2.3, length=5, fade=(0.02, 2.5), **through_walls(350))], 0.3, -9)
    recordings.build(stage, "thunder_far", 5, [layer(roll, start=5, length=5, fade=(0.5, 2.5), **through_walls(600))], 0.2, -10)


def pad(stage):
    with open(os.path.join(HERE, SCORE)) as score:
        text = score.read()
    os.makedirs(os.path.join(stage.project, "music"), exist_ok=True)
    stage.order("music.build", project=stage.project, text=text, out=os.path.join(stage.project, "music", "night_shift.wav"))


def build(stage):
    for part in (storm, pump, riser, small, thunder, pad):
        part(stage)

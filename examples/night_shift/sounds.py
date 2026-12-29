"""What the film is heard with: beds that lie under a place, single sounds on the cut, a dark pad.

Cut from CC0 recordings (docs/SOUND.md); only the blow at the end has a synthetic bottom. Event names are used by
the `sound` lines of night_shift.film."""
import os
import shutil

import recordings
from recordings import clip, layer
from stage import HERE

SCORE = "music/night_shift.score"
WIND, SEA, SPRAY = 256862, 425074, 82270
THUNDER, THUNDER_ROLL = 394071, 399326


def beds(stage):
    def cut(number, **more):
        return layer(clip(stage, number), **{"fade": (0.6, 1.6), **more})

    recordings.build(stage, "bed_storm", 9, [
        cut(WIND, start=2, length=9, gain=-6), cut(SEA, start=4, length=9, gain=2), cut(SPRAY, start=6, length=9, gain=-3)], 0.05, -4)
    walls = {"filter": "lowpass", "cutoff": 520}
    recordings.build(stage, "bed_storm_inside", 24, [
        cut(WIND, start=0.5, length=24, gain=-4, **walls), cut(SPRAY, start=2, length=24, gain=-2, **{**walls, "cutoff": 300})], 0.25, -10)


def pump(stage):
    """Runs from the first picture inside until the power goes; the end is a machine that spins down."""
    motor = clip(stage, 136859)
    recordings.build(stage, "bed_pump", 18, [
        layer(motor, start=0.5, length=18, gain=-3, fade=(0.05, 0.6), filter="lowpass", cutoff=900)], 0.2, -12)


def single(stage):
    def one(name, seconds, layers, reverb=0.2, peak=-3):
        recordings.build(stage, name, seconds, layers, reverb, peak)

    one("thunder_close", 7, [layer(clip(stage, THUNDER), length=7, fade=(0.002, 2.5))], 0.15, -2)
    one("thunder_far", 8, [layer(clip(stage, THUNDER_ROLL), length=8, fade=(0.3, 3), filter="lowpass", cutoff=700)], 0.3, -8)


def pad(stage):
    os.makedirs(os.path.join(stage.project, "music"), exist_ok=True)
    shutil.copy(os.path.join(HERE, "night_shift.score"), os.path.join(stage.project, SCORE))
    stage.order("music.build", project=stage.project, score=SCORE, out="music/night_shift.wav")


def build(stage):
    beds(stage)
    pump(stage)
    single(stage)
    pad(stage)

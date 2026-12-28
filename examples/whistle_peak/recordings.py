"""Sounds cut from real recordings.

Two libraries: CC0 clips from asset.import (FSD50K), which lie in the project
with their licence, and the instruments Aulos fetches for the music.
"""
import json
import os
import wave

SOURCE = "fsd50k"


def instrument(path):
    """A file of the Aulos instrument library."""
    library = os.environ.get("AULOS_LIBRARY") or os.path.expanduser("~/.cache/aulos/vsco2")
    return os.path.join(library, path)


def clip(place, number):
    """A CC0 clip in the project, fetched and listed on first use."""
    file = os.path.join(place.project, "assets", "library", SOURCE, str(number), "%d.wav" % number)
    if not os.path.exists(file):
        place.order("asset.import", project=place.project, source=SOURCE, id=str(number))
    return file


def layer(file, at=0.0, start=0.0, length=1.0, gain=0.0, fade=(0.01, 0.15), **more):
    """A piece of a recording: from `start` seconds into the file, `at` seconds into the sound."""
    return dict({"source": "sample", "file": file, "at": at, "start": start, "length": length, "gain": gain,
                 "attack": fade[0], "release": fade[1]}, **more)


def build(place, name, duration, layers, reverb=0.12, peak=-3, **more):
    """`more`: further keys of the recipe (docs/SOUND.md), such as loop, bus and event."""
    recipe = {"duration": duration, "tail": 0.6, "peak": peak, "layers": layers,
              "fx": [{"type": "reverb", "decay": 1.4, "mix": reverb}], **more}
    place.order("sound.build", project=place.project, name=name, recipe=recipe)


def spoken_lines(place, folder):
    """The voice of the park: one event per line and language (voice/README.md)."""
    with open(os.path.join(folder, "lines.json"), encoding="utf-8") as f:
        loud = {key.replace(".", "_") for key in json.load(f)["loudspeakers"]}
    for file in sorted(os.listdir(folder)):
        name, ending = os.path.splitext(file)
        if ending != ".wav" or name == "reference":
            continue
        path = os.path.join(folder, file)
        with wave.open(path) as recording:
            seconds = recording.getnframes() / recording.getframerate()
        # What the loudspeakers of the whole valley say rings longer than a voice in a room.
        reverb = 0.35 if name.rsplit("_", 1)[0] in loud else 0.08
        build(place, name, seconds, [layer(path, length=seconds, fade=(0.005, 0.05))], reverb)


def note(place, name, path, length, rate=1.0, reverb=0.25):
    """One note of an instrument; `rate` retunes it, a list of [seconds, rate] glides."""
    build(place, name, length, [layer(instrument(path), length=length, freq=rate, fade=(0.015, 0.12))], reverb)

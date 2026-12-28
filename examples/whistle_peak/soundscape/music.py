"""The music of the game, rendered from the scores beside this file (docs/SOUND.md).

Two adaptive sets (`park`, `hunted`), one stinger of the latter, and three cues that
scripts/mood.js plays as ordinary events.
"""
import os
import shutil

import recordings

HERE = os.path.dirname(os.path.abspath(__file__))
# set: layers as (tracks, intensity they start at)
SETS = {
    "park": [(["box", "organ", "vc"], 0.0), (["harp", "vla"], 0.4)],
    "hunted": [(["low", "glass", "box"], 0.0), (["heart", "pluck"], 0.4), (["run", "drive", "horns", "timp"], 0.75)],
}
STINGERS = {"hunted": ["seen"]}
# event: (score, volume)
CUES = {"cue_close": ("cue_close", 0.6), "cue_open": ("cue_open", 0.6), "sting_caught": ("caught", 0.55)}
LONGEST_CUE = 45.0          # s; the silence after the last note is trimmed off


def render(place, score, out, **more):
    folder = os.path.join(place.project, "music")
    os.makedirs(folder, exist_ok=True)
    shutil.copy(os.path.join(HERE, score + ".score"), folder)
    place.order("music.build", project=place.project, score="music/%s.score" % score, out=out, **more)


def add_sounds(place):
    for stingers in STINGERS.values():
        for name in stingers:
            # stinger files lie next to the bank
            render(place, name, "assets/audio/%s.wav" % name)
    for name, layers in SETS.items():
        render(place, name, "assets/audio/music/%s.wav" % name, name=name,
               layers=[{"tracks": tracks, "from": start} for tracks, start in layers],
               stingers=[{"name": sting, "file": sting + ".wav", "quantize": "beat"}
                         for sting in STINGERS.get(name, [])])
    for event, (score, volume) in CUES.items():
        render(place, score, "music/%s.wav" % score)
        layer = recordings.layer(os.path.join(place.project, "music", score + ".wav"), length=LONGEST_CUE)
        recordings.build(place, event, LONGEST_CUE, [layer], reverb=0.0, bus="music", event={"volume": volume})

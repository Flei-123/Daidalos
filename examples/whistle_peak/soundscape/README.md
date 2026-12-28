# examples/whistle_peak/soundscape

What the chapter sounds like besides its notes and effects.

- `ambience.py` loops per scene and small sounds now and then, cut from CC0 recordings.
- `steps.py` one footstep event per touch material.
- `music.py` renders the `*.score` files into two adaptive sets, a stinger and three cues.
- Entry point: `add_sounds(place)` of each module, called by `../build.py` (not with `--silent`).
- `../scripts/mood.js` decides what plays when. The scores give the story away.

Buses: `sfx` for ambience and steps, `music` for everything from a score; nothing on master.
Mix: all events are normalised to the same peak, their `volume` sets them against the
notes and voices (which stay at 1.0).

Check: `dai sound.record` during a playtest, then `dai sound.check` (docs/SOUND.md).

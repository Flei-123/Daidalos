# whistle_peak/film

The film "Whistle Peak" (40 s, 16 bars at 96 bpm). It gives the story away.

Entry: `../build_film.py`, which builds the park first and adds two scenes of its own.

- `scenes.py` the scenes: `film_park` (train on the rails) and `film_crash` (rails broken).
- `backdrop.py` the park from the same functions as the game, with valley and lake.
- `shore.py` the lit lake shore under the ride.
- `train.py`, `track.py` cars and the line by the metre; `wall.py` the television wall and the
  faults of its sets.
- `blaze.py` ignition and fires, `snowburst.py` the snow the first strike throws up.
- `street.py` waking and stumbling lights, bunting, wind-driven snow; `ride_lights.py` the two
  lamps that travel with the close looks at the train.
- `wreck.py` the crash. Only the start is given (`scripts/film_throw.js`), physics does the rest.
- `timeline.py`, `ride_shots.py`, `camera.py` the film file.
- `rides.py` turns carousel, big wheel and chair swing by the time of the film.
- `finale.py` the televisions of the last picture that come on one after the other.
- `sounds.py`, `whistle_peak_film.score` effects (cut from CC0 recordings, see
  `../recordings.py`) and music. No synth tones: a film sounds like its sources.

Test: `tests/park_check.py` builds the film too and runs `film.info` on it.

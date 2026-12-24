# src/film

A film from one text file (format and craft: docs/FILM.md), rendered by the
running game in one process. Callers: `src/agent/commands/cmd_film.cpp`
(`film.info`, `.render`, `.sheet`, `.check`).

| File | |
|---|---|
| `film.hpp` | the film as data |
| `parse*.cpp`, `words.cpp`, `time_value.cpp` | the file format; new statements go into the table in `parse.cpp` |
| `curve.cpp` | keys, easing, pulses |
| `bindings.cpp` | what a target (`cam.`, `fx.`, `env.`, `<node>.<property>`) means in a scene |
| `stage.cpp`, `looks.cpp`, `rig.cpp` | the game at a moment: takes, ticks, properties, effects, camera |
| `projector.cpp`, `pixels.cpp`, `captions.cpp` | pictures: sub frames, fades, dissolves, subtitles |
| `audio_mix.cpp` | music and bank events, mixed offline |
| `encoder.cpp`, `export.cpp` | ffmpeg or PNG + WAV |
| `check*.cpp` | what `film.check` reports |

Rules that keep a jump to a moment equal to playing up to it:
- a shot is a take: its scene is loaded again and ticked from zero,
- tracks are written before every tick,
- a picture never reads the history of another one (no TAA; edges come from
  shifted sub frames).

Writing into the running game goes through `src/game/staging.hpp`, so there is
one property table for `scene.set`, behaviours and films.

Tests: `tests/test_film.cpp` (format and curves), `tests/agent_film.py`
(through `build/dai`, part of `tests/test_agent.py`).

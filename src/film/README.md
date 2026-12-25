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
| `screens.cpp`, `display_size.cpp` | recordings on materials: which display shows what (GPU side: `src/rhi_vulkan_display.cpp`) |
| `video_time.cpp` | which recording picture a film time shows |
| `video_source.cpp`, `video_file.cpp`, `video_folder.cpp` | one picture at a time out of a video (ffmpeg) or a folder |
| `audio_mix.cpp` | music and bank events, mixed offline |
| `ffmpeg.cpp` | starting ffmpeg and piping to and from it |
| `encoder.cpp`, `export.cpp` | ffmpeg or PNG + WAV |
| `check*.cpp` | what `film.check` reports |

Rules that keep a jump to a moment equal to playing up to it:
- a shot is a take: its scene is loaded again and ticked from zero,
- tracks are written before every tick,
- a recording's picture comes from the picture's film time, the same for all its
  sub frames,
- a picture never reads the history of another one (no TAA; edges come from
  shifted sub frames).

Writing into the running game goes through `src/game/staging.hpp`, so there is
one property table for `scene.set`, behaviours and films.

Tests: `tests/test_film.cpp` (format, curves, recording times), `tests/agent_film.py`
and `tests/agent_film_video.py` (through `build/dai`, part of `tests/test_agent.py`).

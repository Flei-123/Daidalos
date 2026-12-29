# src/film

Shipped with every game: the runtime plays sequences with the same parser.

A film from one text file (format and craft: docs/FILM.md), rendered by the
running game in one process. Callers: `src/agent/commands/cmd_film.cpp`
(`film.info`, `.render`, `.sheet`, `.check`).

| File | |
|---|---|
| `film.hpp` | the film as data |
| `moment.cpp` | what a shot writes into the scene at a moment, for the renderer and the game |
| `blink.cpp` | the eyelids of `blink=` cuts |
| `live/` | the same film played inside the running game |
| `parse*.cpp`, `words.cpp`, `time_value.cpp` | the file format; new statements go into the table in `parse.cpp` |
| `track.hpp` | a value that changes over time, for tracks and title options |
| `curve.cpp` | keys, easing, pulses |
| `bindings.cpp` | what a target (`cam.`, `fx.`, `env.`, `<node>.<property>`) means in a scene |
| `stage.cpp`, `looks.cpp`, `rig.cpp`, `lens.hpp` | the game at a moment: takes, ticks, properties, effects, camera |
| `projector.cpp` | has the renderer draw: moments gathered into a picture, footage, dissolving shots |
| `darkroom.cpp`, `finisher.cpp`, `pixels.cpp` | what happens to a drawn picture, on a thread of its own: dissolves, titles, fades, on to the encoder |
| `spent.hpp` | where the time went, stage by stage (`spent_ms` of `film.render`) |
| `title/` | titles: `say` and `style`, layout, motion, painting |
| `footage.cpp` | finished videos and pictures over the whole frame |
| `screens.cpp`, `display_size.cpp` | recordings on materials: which display shows what (GPU side: `src/rhi_vulkan_display.cpp`) |
| `video_time.cpp` | which recording picture a film time shows |
| `video_source.cpp`, `video_file.cpp`, `video_pictures.cpp` | one picture at a time out of a video (ffmpeg), a picture or a folder of pictures |
| `speech.cpp` | lines somebody says: mouth shapes of the speaker as tracks (sounds: `src/motion/lips/`) |
| `audio_mix.cpp` | music, voices and bank events, mixed offline; music steps back for a voice |
| `ffmpeg.cpp` | starting ffmpeg and piping to and from it |
| `encoder.cpp`, `export.cpp` | ffmpeg or PNG + WAV |
| `check*.cpp` | what `film.check` reports |
| `direction/` | shots in film language: camera, light, plan, composition checks |

Rules that keep a jump to a moment equal to playing up to it:
- a shot is a take: its scene is loaded again and ticked from zero,
- tracks are written before every tick,
- a recording's picture comes from the picture's film time, the same for all its
  frames,
- titles are a function of the film time alone and are painted onto the finished
  picture,
- a picture never reads the history of another one (no TAA; edges come from
  shifted frames).

Three things work at once, so none waits for the others: the game and the
graphics card on the next picture, the copy of the last ones
(`dai_render_readback_begin`), and the darkroom. The renderer belongs to the
first of them alone; whatever needs it happens in the projector.

Writing into the running game goes through `src/game/staging.hpp`, so there is
one property table for `scene.set`, behaviours and films.

Tests: `tests/test_film.cpp` (format, curves, recording times),
`tests/test_titles.cpp` (titles and their check), `tests/agent_film.py`
with its parts `tests/agent_film_*.py` (through `build/dai`, part of `tests/test_agent.py`).

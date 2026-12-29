# src/film/direction

Film language: a shot says `frame`, `light`, `allow` (docs/FILM.md) and this
folder decides camera, focus and set lamps, plans films from a brief and judges
the pictures. Callers: `../stage.cpp`, `../live/playback.cpp`, `../check.cpp`,
`film.plan` / `film.sheet` in `src/agent/commands/`.

| File | |
|---|---|
| `spec.hpp`, `parse_direction.cpp` | the statements as data |
| `vocabulary.cpp`, `light_styles.cpp` | the numbers behind the words, as tables |
| `subject.cpp` | what a name means in the loaded scene |
| `composition.cpp` | size, place in the picture, line between two; no obstacles |
| `solver.cpp`, `sight*.cpp` | the nearest free camera that sees the subject |
| `motion.cpp` | the camera at a time |
| `lamps.cpp`, `director.cpp` | set lamps, one shot put together |
| `plan*.cpp` | brief to film file; genres are a table in `plan_rules.cpp` |
| `review*.cpp`, `guides.cpp` | findings of `film.check`, overlays of `film.sheet` |

Same input, same picture: nothing here keeps state between takes.

Tests: `tests/test_film_direction.cpp` (solver and moves, no renderer),
`tests/agent_film.py` (through `build/dai`).

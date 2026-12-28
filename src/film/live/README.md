# src/film/live

A film file played inside the running game (docs/FILM.md "In the game").
Caller: `src/game/game_cutscene.cpp`.

- `playback.cpp`: shot by shot on the loaded scene: tracks, camera, effects, cues.
- `handover.cpp`: the eased way between a shot's camera and the player's.

Test: `tests/agent_cutscene.py` (on `examples/arrival`), format in `tests/test_film.cpp`.

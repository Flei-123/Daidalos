# src/game

The game session: one project, loaded and running, with no editor code. It is
what ships (`examples/runtime_main.cpp`) and what agents drive (`src/agent/`),
so both behave the same.

- Entry point: `game.hpp` (start, begin_play, step/advance, render_frame, stop).
- `game_script*.cpp` behaviours and their hosts, `game_scene_load.cpp` VFS and
  prefabs, `game_renderer/_materials/_lights/_hud/_postfx.cpp` the picture,
  `game_audio.cpp` sound.
- `game_state.hpp` is private to this folder.
- Tests: `tests/test_agent.py`; gate `tools/check_core_headless.sh` (no editor
  symbols); `tools/oddjobs_check.py` plays a full game through the runtime.

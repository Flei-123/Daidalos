# include/script

Engine globals for behaviours that are plain JavaScript over the native calls
`__game` and `__game_list` (`src/game/script_calls.hpp`).

- Included by `include/dai_prelude.h`, before the kit, so every host has them.
  Outside a running game (editor play mode) the calls answer nothing.
- Each file is one raw string that the prelude appends.
- `physics.inl` `physics.raycast`. Reference: `docs/GAME_API.md`.
- Tests: `tests/agent_rays.py` (part of `tests/test_agent.py`).

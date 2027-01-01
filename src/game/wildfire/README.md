# src/game/wildfire

Fire running over the ground (docs/DESTRUCTION.md).

- `spread.*` pure cell grid: heat, wind, burning out.
- `wildfire.cpp` flames, smoke and scorch marks for it.
- `wildfire_calls.cpp` `kit.wildfire` and `kit.crater` (the digging is `../land_edit.cpp`).

Tests: `tests/test_wildfire.cpp`, `tests/agent_destruction.py`.

# src/game/power

The power grid of a running scene (docs/POWER.md).

- `power_grid.*` the grid as plain data: supply, fuses, branches, batteries.
  No document and no clock.
- `game_power.*` reads the grid out of the scene, runs one tick, calls
  `powerChanged` and switches off what a dark node shows. Callers: `game.cpp`
  (tick), `game_lights.cpp`, `game_history.cpp` (checksum), lamp strings,
  glowing glass and screens.
- `power_calls.cpp` answers `kit.powered` and `kit.power.*`.
- Tests: `tests/test_power.cpp`, `tests/agent_power.py`.

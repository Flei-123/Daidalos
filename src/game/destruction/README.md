# src/game/destruction

Structures that break and fall while the game runs (docs/DESTRUCTION.md).

- `support.*`, `tipping.cpp`, `contact.*` pure solver: what holds what, what is crushed, what tips.
- `breakable.cpp` set up and blows, `collapse.cpp` the budgeted fall, `debris.cpp` pieces leaving.
- `rubble_meshes.*` pure meshes of cracked slabs (`src/dai_fracture.cpp`) and clods, `rubble.*` the loose bits in flight
  (also thrown by `land_edit.cpp` for craters).
- `destruction_calls.cpp` `kit.breakable` (include/kit/destruction.inl).

Callers: `game.cpp` (tick). Tests: `tests/test_destruction.cpp`, `tests/test_rubble_meshes.cpp`, `tests/agent_destruction.py`.

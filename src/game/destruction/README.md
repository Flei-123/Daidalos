# src/game/destruction

Structures that break and fall while the game runs (docs/DESTRUCTION.md).

- `support.*`, `tipping.cpp`, `contact.*` pure solver: what holds what, what is crushed, what tips.
- `breakable.cpp` set up and blows, `collapse.cpp` the budgeted fall, `debris.cpp` pieces leaving.
- `destruction_calls.cpp` `kit.breakable` (include/kit/destruction.inl).

Callers: `game.cpp` (tick). Tests: `tests/test_destruction.cpp`, `tests/agent_destruction.py`.

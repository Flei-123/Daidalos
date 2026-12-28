# Slime

A node with `slime.enabled` (`scene.add kind=slime`). Docs: docs/SLIME.md.

- `slime_pipe.cpp` a column in a pipe or tank, `slime_wall.cpp` runs on a wall (no engine
  state, no memory: the same spec gives the same triangles)
- `slime_sheet.cpp` what both are put together from
- `game_slime.cpp` nodes to specs, meshes and the material (`shaders/include/slime.glsl`)

Callers: `game_lights.cpp` (each picture); `kit.slime` (`include/kit/slime.inl`) moves it.
Tests: `tests/test_slime.cpp`, `tests/agent_slime.py`.

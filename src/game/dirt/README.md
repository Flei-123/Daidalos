# Dirty ground

A node with `dirt.enabled` (`scene.add kind=dirt`). Docs: docs/DIRT.md.

- `dirt_layout.cpp` mud, puddles, ruts, litter, snow edges as triangles (no engine state)
- `game_dirt.cpp` lays them on what is solid below and dresses them

Callers: `game_lights.cpp` (each picture). Tests: `tests/agent_scene_kit.py`.

# Swarms

A node with `swarm.enabled` (`scene.add kind=swarm asset=...`). Docs: docs/SWARM.md.

- `swarm_steer.cpp` walking, turning, keeping apart (no engine state)
- `game_swarm.cpp` ways from the navigation, goal node or viewer

Callers: `game.cpp` (every tick), `game_poses.cpp` draws the walkers.
Tests: `tests/agent_scene_kit.py`.

# Strings of lights

A node with `lights.enabled` (`scene.add kind=lights`). Docs: docs/LIGHT_STRINGS.md.

- `light_string_shape.cpp` hooks, sag, bulb places (no renderer)
- `game_light_strings.cpp` meshes, glow, flicker, real lamps

Callers: `game_lights.cpp` (each picture), `game_renderer.cpp` (instances).
Tests: `tests/agent_scene_kit.py`.

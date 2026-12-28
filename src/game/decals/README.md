# Decals

Pictures on surfaces: nodes with `decal.enabled` (`scene.add kind=decal`) and what behaviours lay
with `kit.decal`. Docs: docs/DECALS.md.

- `laid_decals.cpp` those of the run: sticking, fading, the oldest makes room
- `decal_calls.cpp` the calls behind `include/kit/decals.inl`
- `game_decals.cpp` both kinds to the renderer, once per picture (`game_renderer.cpp`)

Drawing: `src/rhi_vulkan_decals.cpp`, `shaders/include/decals.glsl`.
Tests: `tests/test_decals.cpp`, `tests/agent_decals.py`.

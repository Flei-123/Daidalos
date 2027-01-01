# effects

Particle shaders a project brings (`assets/shaders/<name>.glsl`, named by `emitter.look`).
`effect_compile.cpp` makes SPIR-V of one, `effect_load.cpp` hands it to the renderer; the
frame around the game's code is `shaders/include/effect_*.glsl`. Used by
`../game_emitters.cpp` and the command `shader.build`. Docs: `docs/EFFECTS.md`.
Tests: `tests/agent_effects.py`.

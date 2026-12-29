# src/light

Light that is computed once and stored: light maps for what stands still, a grid
of light probes for everything that moves through it.

- `baked_light.hpp` the result as plain data, `light_file.cpp` the `.light` file
  next to a scene. Both are part of the core: a shipped game reads them.
- `photo_sky.*` a photographed sky: the picture, a small copy for the baker, its sun.
- Lamp groups are kept apart in `BakedLight::groups`, so the game can dim them
  (`src/game/game_lamp_groups.cpp`, `src/rhi_vulkan_light_groups.cpp`).
- `bake/` turns a scene into a `BakedLight`. Part of the modelling archive
  (`tools/build_model_lib.sh`), no renderer, no game. Entry point `bake/bake.hpp`.
- A mesh that cannot be unwrapped stays lit live; `light.bake` lists it under
  `skipped`.
- Callers: `src/game/game_baked_light.cpp` (wears the result),
  `src/agent/commands/cmd_light.cpp` (`light.bake`, `light.status`).
- The GPU side is `src/rhi_vulkan_baked_light.cpp` and
  `shaders/include/baked_light.glsl`.
- Light bounced live uses the same probe textures, filled every frame:
  `src/rhi_vulkan_bounce*.cpp`, `shaders/bounce.frag`, `tests/test_bounce.cpp`.
- Tests: `tests/test_light_bake.cpp`, `tests/test_baked_light.cpp`,
  `tests/agent_light.py`. How to use it: `docs/LIGHTING.md`.

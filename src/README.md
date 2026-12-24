# src

Engine, asset and renderer sources; one translation unit per job.

The Vulkan backend is `rhi_vulkan*`, the only place Vulkan types may appear
(`build.sh` checks it). Public API: `include/dai_render.h`, shared internals:
`rhi_vulkan.hpp`.

| file | job |
|---|---|
| `rhi_vulkan.cpp` | device creation and teardown |
| `rhi_vulkan_frame.cpp` | records one frame: uniforms, passes, submit |
| `rhi_vulkan_draw_list.cpp`, `_lod.cpp` | culling per view and shadow cascade, levels of detail, batching |
| `rhi_vulkan_baked_light.cpp`, `_image.cpp` | light maps and light probes (docs/LIGHTING.md); images and their upload |
| `rhi_vulkan_reflection_probes.cpp`, `_reflection_filter.cpp` | pictures of the surroundings for smooth surfaces, blurred by roughness |
| `rhi_vulkan_sky.cpp` | a photographed sky |
| `rhi_vulkan_shadow_maps.cpp` | shadow map arrays: drawing and reusing them |
| `rhi_vulkan_shadow.cpp`, `_spot_shadow.cpp` | light cameras of the sun's cascades and of spot lights |
| `dai_effects.cpp` | names, levels and defaults of the render effects (no Vulkan) |
| `rhi_vulkan_effects.cpp`, `_antialias.cpp` | render effects between scene and overlays |
| `rhi_vulkan_fullscreen.cpp` | one fullscreen pass, used by every screen space effect |
| `rhi_vulkan_timing.cpp` | GPU time of a frame |
| `rhi_vulkan_terrain.cpp`, `dai_terrain_lod.cpp` | terrain drawing; node selection (no Vulkan) |
| `rhi_vulkan_water.cpp`, `_reflection.cpp` | water surface; mirrored pass at high quality |
| `rhi_vulkan_output.cpp` | the one tone mapping pass, lines, UI |
| `rhi_vulkan_post.cpp` | post effects on the finished picture |
| `rhi_vulkan_mesh.cpp`, `_texture.cpp`, `_state.cpp` | host facing resources and settings |
| `rhi_vulkan_targets.cpp`, `_resources.cpp` | render targets, buffers, barriers |
| `rhi_vulkan_pipeline.cpp`, `_pipelines.cpp` | the shared pipeline builder and its users |

Rendering behaviour: `docs/RENDERING.md`. Tests: `tools/run_tests.sh`.

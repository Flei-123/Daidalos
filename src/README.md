# src

Engine, asset and renderer sources; one translation unit per job.

The Vulkan backend is `rhi_vulkan*`, the only place Vulkan types may appear
(`build.sh` checks it). Public API: `include/dai_render.h`, shared internals:
`rhi_vulkan.hpp`.

| file | job |
|---|---|
| `rhi_vulkan.cpp` | device creation and teardown |
| `rhi_vulkan_frame.cpp` | records one frame, pass by pass |
| `rhi_vulkan_depth.hpp` | the depth convention (reversed: 1 near, 0 far); gate `tests/agent_depth.py` |
| `rhi_vulkan_frames.cpp` | the two frames CPU and GPU work on at the same time, and what each of them owns |
| `rhi_vulkan_uniforms.cpp` | cameras, light and weather for the shaders |
| `rhi_vulkan_present.cpp`, `_window*.cpp` | swapchain, one way for all; X11, Win32, Wayland windows (`_window_linux` picks X11 or Wayland at run time; Wayland keys: `wayland_keyboard.cpp`, test `test_wayland_keyboard`) |
| `rhi_vulkan_draw_list.cpp`, `_lod.*` | culling per view and shadow cascade, levels of detail, batching |
| `rhi_vulkan_warm.cpp`, `_loading.cpp`, `_pipeline_cache.*` | builds every variant ahead on worker threads, the loading picture, the driver's cache on disk (docs/STREAMING.md) |
| `rhi_vulkan_underwater.cpp` | the view under water and the water of rooms (docs/DIVING.md) |
| `rhi_vulkan_baked_light.cpp`, `_image.cpp` | light maps and light probes (docs/LIGHTING.md); images and their upload |
| `rhi_vulkan_reflection_probes.cpp`, `_reflection_take.cpp`, `_reflection_filter.cpp` | pictures of the surroundings for smooth surfaces, blurred by roughness |
| `rhi_vulkan_particles.cpp`, `_smoke_shadow.cpp`, `particles/` | smoke, flames and flakes in the light of the scene, their shadow in the sun (docs/EFFECTS.md) |
| `rhi_vulkan_side_view.cpp`, `_held_view.hpp` | the scene once more, for a screen in it (docs/SCREENS.md); what the host has set, kept meanwhile |
| `rhi_vulkan_rays.cpp`, `_ray_meshes.cpp`, `_ray_tree.cpp` | the scene as shaders walk it with rays: things, triangles, trees over both |
| `rhi_vulkan_ray_units.cpp`, `_ray_structures.cpp` | the same scene for the ray units of a card that has some, instead of the trees |
| `rhi_vulkan_picture_layers.cpp` | many textures as layers of one image, for rays and decals |
| `rhi_vulkan_decals.cpp`, `_decal_cells.cpp` | what lies on surfaces: which of it is near a pixel, and its pictures (docs/DECALS.md) |
| `rhi_vulkan_area_lamps.cpp` | the tables for light of glowing rectangles |
| `rhi_vulkan_sky.cpp`, `_painted_sky.cpp` | a photographed sky; one painted from colour stops |
| `rhi_vulkan_air.cpp` | haze between mountains and mist in banks |
| `dai_glow.cpp` | edge-lit glass: its emissive map and its lamps (no Vulkan) |
| `rhi_vulkan_shadow_maps.cpp` | shadow map arrays: drawing and reusing them |
| `rhi_vulkan_shadow.cpp`, `_lamp_shadow.cpp` | light cameras of the sun's cascades and of lamps |
| `dai_effects.cpp` | names, levels and defaults of the render effects (no Vulkan) |
| `rhi_vulkan_effects.cpp`, `_antialias.cpp` | render effects between scene and overlays |
| `rhi_vulkan_gather.cpp` | one picture out of many frames, as film gathers light (`dai_render_gather`) |
| `rhi_vulkan_denoise.cpp` | the grain of traced rays filtered out of that picture (effects `denoise`) |
| `rhi_vulkan_motion.cpp` | motion blur: the way of each pixel since the last frame, and its smear (`dai_render_motion`) |
| `rhi_vulkan_readback.cpp` | finished pictures back to the CPU, several on their way at once |
| `rhi_vulkan_fullscreen.cpp` | one fullscreen pass, used by every screen space effect |
| `rhi_vulkan_timing.cpp` | GPU time of a frame and of each of its passes |
| `rhi_vulkan_sight.cpp` | which displays are behind something else, by occlusion queries |
| `frame_times.hpp` | medians of both over many frames, for `dai perf` and `tools/hall` |
| `rhi_vulkan_glass.cpp`, `_glass_order.cpp`, `_scene_targets.cpp` | the picture behind bending glass; which glass needs one; the images the scene is drawn into (docs/GLASS.md) |
| `rhi_vulkan_terrain.cpp`, `dai_terrain_lod.cpp` | terrain drawing; node selection (no Vulkan) |
| `rhi_vulkan_scatter.cpp` | thousands of copies of one model: cells, levels, far stage |
| `rhi_vulkan_texture_read.cpp` | a material's colour map back in memory |
| `rhi_vulkan_ground.cpp` | rock, growth and snow on the terrain |
| `rhi_vulkan_water.cpp`, `_reflection.cpp` | water surface; mirrored pass at high quality |
| `rhi_vulkan_sea.cpp`, `_storm.cpp`, `sea/` | waves that move that surface; wind in the rain, lightning, places waves have wetted (docs/SEA.md) |
| `rhi_vulkan_output.cpp` | the one tone mapping pass, lines, UI |
| `rhi_vulkan_kept.cpp` | the world of a paused game kept as a picture, new overlays on it |
| `rhi_vulkan_post.cpp` | post effects on the finished picture |
| `rhi_vulkan_mesh.cpp`, `_texture.cpp`, `_state.cpp` | host facing resources and settings |
| `rhi_vulkan_targets.cpp`, `_resources.cpp` | render targets, buffers, barriers |
| `rhi_vulkan_caster_trace.cpp` | whether what throws shadows moved enough to draw a map again |
| `rhi_vulkan_lamp_grid.cpp` | which lamps reach which part of the ground |
| `rhi_vulkan_upload.cpp` | the one way into graphics memory (geometry, ray data) |
| `rhi_vulkan_pipeline.cpp`, `_pipelines.cpp` | the shared pipeline builder and its users |

## Simulation and scene

| file | job |
|---|---|
| `dai_engine.cpp` | the world, ticks, rollback, save files (no physics library types) |
| `dai_constraints.cpp` | joints and vehicles: lifetime, pedals, replay |
| `dai_world.hpp` | what those two share |
| `dai_surface.cpp` | the named surfaces |
| `physics_talos.cpp`, `physics_talos_vehicle.cpp` | the only places Talos types appear |
| `physics_null.cpp` | gravity only, the leak test of the boundary |
| `dai_scene.cpp`, `_instances.cpp` | entities; what gets drawn each frame |
| `dai_doc_sync.cpp`, `_follow.cpp`, `_vehicle.cpp` | keep the running world in step with the document |

Rendering behaviour: `docs/RENDERING.md`. Tests: `tools/run_tests.sh`
(physics: `tests/test_surfaces.cpp`, `tests/test_vehicle.cpp`).

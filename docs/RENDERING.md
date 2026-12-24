# Rendering

## Light and tone mapping

The world is rendered into a linear HDR target (B10G11R11, RGBA16F where that
is missing). `shaders/tonemap.frag` is the only place that applies exposure
(`dai_render_exposure`), the ACES curve and gamma; lines and UI are drawn after
it and keep their colours. `build.sh` fails when another shader tone maps.
Post effects (`docs/POSTFX.md`) run on the finished picture.

Sun, lamps, surroundings and light that is baked: `docs/LIGHTING.md`.

Blending (particles, water) now happens in linear light.

## Terrain

`dai_render_terrain` takes a square heightmap (up to 4097 samples), four
material layers blended by an RGBA weight map (built from height and slope when
absent) and draws it as a quadtree of 16x16 grids. Vertices morph towards the
next coarser grid before a node changes level, so levels meet without cracks
and without popping. `dai_world_set_terrain` gives physics the same triangles.

## Mesh levels of detail

`dai_render_mesh_create_lods` takes up to `DAI_MAX_LOD_LEVELS` meshes, finest
first. Each instance picks a level from its projected height as a share of the
view (`screen_size`, strictly decreasing after level 0); `dai_render_lod_bias`
shifts all of them. Producing the levels (simplification) is not the
renderer's job.

## Water

`dai_render_water` draws one horizontal lake: two scrolling normal maps,
Fresnel, depth colour and soft shore taken from the terrain's heightmap, sun
shadow, a line of foam. `time` comes from the host, so pictures are
reproducible. One lake at a time; the camera is expected above the surface.

## Quality (`dai_render_quality`)

| | low | medium (default) | high |
|---|---|---|---|
| shadow filter | 3x3 | 5x5 | 5x5 |
| water mirrors | sky | sky and terrain silhouette | the scene, second pass at half size |
| terrain detail distance | 1x | 1x | 1.5x |
| mesh levels | switch at twice the size | as given | as given |

`DAI_QUALITY_ULTRA` equals high here; it only allows more of the effects below.

Low is meant for integrated graphics. Two settings are chosen when the renderer
is created and are not part of the level: `msaa` and `shadow_size`.

Gorge view, camera flying, on an AMD Radeon integrated GPU (Ryzen 7 5825U,
Windows, 23.12.2026, machine about 70% busy with other work), milliseconds per
frame including the wait for the GPU:

| | 1280x720 | 1920x1080 |
|---|---|---|
| low, 4x MSAA | 17 | 22 |
| medium, 4x MSAA | 19 | 24 to 27 |
| high, 4x MSAA | 21 to 22 | not measured |
| low, 4x MSAA, shadow map 1024 | 15 to 16 | not measured |
| low, no MSAA, shadow map 1024 | not measured | 17 to 19 |

Intel Iris Xe has not been measured.

## Render effects (`dai_render_effects`)

Bloom, contact occlusion, floor reflections, spot light shadows, edge smoothing,
depth of field and night vision. `include/dai_effects.h` is the reference. They are
off until something asks for them; then every effect that is not named follows
the quality level:

| | low | medium | high | ultra |
|---|---|---|---|---|
| `occlusion` | - | SSAO | GTAO | GTAO |
| `reflections` (floors) | - | - | - | on |
| `spot_shadows` | - | 2 lights, 1024 | 4 lights, 1024 | 4 lights, 2048 |
| `antialias` | - | FXAA | TAA | TAA |
| multisampling | 4x | 4x | TAA instead | TAA instead |
| `bloom` | - | on | on | on |
| `light_shafts` (only with fog) | - | - | on | on |
| `depth_of_field`, `night_vision` | - | - | - | - |

The last row is a look, so no level switches it on. Four ways to ask, all with
the same names:

| from | how |
|---|---|
| C | `dai_effects_parse("quality=high occlusion=ssao", &fx, &quality, ...)` or the struct, then `dai_render_quality`, `dai_render_effects` |
| scene file | the camera's `camera.effects` property (`camfx` line): `quality=high depth_of_field=on focus_distance=4` |
| behaviour | `fx.set({ quality: "high", night_vision: 0.4 })`, `fx.off()` returns to the scene's |
| `dai` / MCP | `effects="quality=ultra"` on `render.shot`, `render.sheet` and `perf`, for that call |

In a running game the later row wins, field by field. `enabled=off` switches all
of them off, a `quality` alone switches the level's effects on.

A frame, in order:

1. shadow maps: sun cascades, then the spots nearest the camera
   (`rhi_vulkan_shadow_maps.cpp`; a map is only redrawn when its light or
   something in its cone moved)
2. the depth of all solid meshes, then the scene in linear light, so each pixel
   is lit once; with floor reflections also normal and reflectance
   (`shaders/include/surface_target.glsl`)
3. occlusion and light shafts at half size, blurred; composite of both and
   reflections; lens (depth of field, night vision) - `rhi_vulkan_effects.cpp`
4. the glow of bright light, six halved pictures laid over each other -
   `rhi_vulkan_bloom.cpp`
5. tone mapping, which mixes in 4.5 % of that glow, then edge smoothing -
   `rhi_vulkan_antialias.cpp`
6. lines and UI, then the post chain (`docs/POSTFX.md`)

What to expect:

- Occlusion darkens the whole surface, not only its ambient light: this is a
  forward renderer and the two are no longer separate. Fog fades it out.
- Reflections show what the camera sees, on smooth and nearly level surfaces
  only. They replace what the surface shows of its reflection probe there
  (`docs/LIGHTING.md`), which is what everything else reflects.
  The lake keeps its own planar mirror and is left out.
- A spot shadow map covers cones up to 160 degrees. Parts of the lamp itself
  need `DAI_RI_NO_SHADOW` when they are more than 5 cm from the light.
- TAA shifts the camera by part of a pixel per frame and averages, also while it
  moves: the last picture is fetched from where each surface was. It replaces
  multisampling. Objects have no motion vectors: their old colours are cut back
  to what is around them now, and dropped where a figure has left. With editor
  lines or a second view the frame falls back to multisampling and FXAA.
- One frame out of TAA is only FXAA. For a photo call `dai_render_still`, which
  draws as many as it takes (`render.shot` and `render.sheet` do). A camera that
  jumps more than a metre starts a new average by itself.
- Depth of field blurs behind the focus, not in front of it.

Milliseconds per frame at 1280x720 including the wait for the GPU, 24.12.2026,
engine at 26c20e6 (`old`: 8faab0a, before baked light, probes and weather).
Hall: moving camera, median of three runs of 150 frames, old and new in turns.
Scenes: `examples/graphics_target`, fixed camera, mean of the runs.

| | low | medium | high | ultra |
|---|---|---|---|---|
| Ryzen 7 5825U, hall, old | 8.3 | 13.3 | 13.9 | 17.3 |
| Ryzen 7 5825U, hall | 8.8 | 14.3 | 15.2 | 18.8 |
| Ryzen 7 5825U, interior | 9.5 | 14.8 | 16.0 | 17.6 |
| Ryzen 7 5825U, street_night | 10.1 | 17.1 | 23.8 | 30.6 |
| RTX 3060, hall, old | 1.1 | 1.7 | 1.8 | 2.2 |
| RTX 3060, hall | 1.1 | 1.9 | 2.0 | 2.4 |
| RTX 3060, interior | 1.7 | 2.4 | 2.5 | 2.5 |
| RTX 3060, street_night | 2.1 | 2.9 | 4.2 | 4.5 |

`tests/test_effects.cpp` holds each of these, and that the picture without
effects is still the one from before they existed.

`build/hall_shot` (`tools/hall`) renders the test view and prints GPU time, also
per pass (`dai_render_gpu_pass`; `dai perf` answers with `gpu_pass_ms`).
`scene_shot.exe` (`tools/scene_shot`) does it for any project's scene on Windows.

### What they cost

GPU milliseconds per frame, `hall_shot` (`tools/hall`), walking camera, 4x MSAA,
23.12.2026. Medians; the rows with a plus are the difference to "none".

| | Radeon iGPU, 1280x720 | RTX 3060, 1280x720 | RTX 3060, 1920x1080 |
|---|---|---|---|
| none | 10.8 | 0.95 | 2.03 |
| SSAO | +1.7 | +0.21 | +0.48 |
| GTAO | +2.5 | +0.30 | +0.70 |
| floor reflections | +4.5 | +0.41 | +0.97 |
| spot shadows, one light | +0.1 | +0.07 | +0.13 |
| FXAA | below noise | +0.05 | +0.11 |
| TAA | below noise | +0.05 | +0.11 |
| depth of field | +1.8 | +0.21 | +0.54 |
| night vision | below noise | +0.04 | +0.10 |
| **low** | 9.6 | 0.89 | 1.90 |
| **medium** | 14.2 | 1.28 | 2.70 |
| **high** | 14.6 | 1.36 | 2.93 |
| **ultra** | 18.9 | 1.74 | 3.80 |

With the effects off the scene costs what it did before they existed: RX 7600 XT,
gorge view, 3840x2160, low, 9.94 ms against 9.95. That needs the pipelines in
three kinds (`ScenePass`): the shadow code for lamps cost 1% even when a branch
skipped it.

The iGPU (Ryzen 7 5825U) changed its clock between runs and had other work, so
its numbers are good to about 1.5 ms; at 1920x1080 a single run gave 17, 22, 24
and 32 ms for the four levels. The RTX numbers repeat to 0.03 ms.

## Never read mapped memory

Host visible buffers are often uncached: reading the instance buffer back to
hash it once cost 70 ms of a 90 ms frame. Keep a CPU copy; `build.sh` checks.

## Looking at it

`build/gorge_shot <out.png> [width height frames low|medium|high]` renders the
fixed test view (`tools/gorge`) and prints frame time, draw calls and
triangles. `build/hall_shot` is the indoor view for the effects.

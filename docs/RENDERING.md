# Rendering

## Light and tone mapping

The world is rendered into a linear HDR target (B10G11R11, RGBA16F where that
is missing). `shaders/tonemap.frag` is the only place that applies exposure
(`dai_render_exposure`), the ACES curve and gamma; lines and UI are drawn after
it and keep their colours. `build.sh` fails when another shader tone maps.
Post effects (`docs/POSTFX.md`) run on the finished picture.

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

## Never read mapped memory

Host visible buffers are often uncached: reading the instance buffer back to
hash it once cost 70 ms of a 90 ms frame. Keep a CPU copy; `build.sh` checks.

## Looking at it

`build/gorge_shot <out.png> [width height frames low|medium|high]` renders the
fixed test view (`tools/gorge`) and prints frame time, draw calls and
triangles.

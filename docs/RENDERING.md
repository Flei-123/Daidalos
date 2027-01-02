# Rendering

## Light and tone mapping

The world is rendered into a linear HDR target (B10G11R11, RGBA16F where that
is missing and for films, `fine_light`). `shaders/tonemap.frag` is the only place that applies exposure
(`dai_render_exposure`), the tone curve and gamma; lines and UI are drawn after
it and keep their colours. `build.sh` fails when another shader tone maps.
Post effects (`docs/POSTFX.md`) run on the finished picture.

Three curves, chosen by the effect `tone_curve`: `aces` (the default) bends every channel alone.
That gives film-like contrast, but very bright blue turns cyan, and orange lamps turn yellow.
`film` (AgX) is as bright and pales bright colours to white the way film does, with room for ten
times more light above a white wall; the looks for films wear it. `neutral` (Khronos PBR Neutral, what Blender calls "Khronos PBR Neutral") keeps the hue
until a colour is so bright that it fades to white; midtones come out darker, so raise
`exposure` by about 1.6. Take it for glowing colours, dawn skies and products.

Sun, lamps, surroundings and light that is baked: `docs/LIGHTING.md`.

Blending (particles, water) now happens in linear light. Smoke, flames and flakes are
drawn over the lit picture before bloom and lens (docs/EFFECTS.md); screens in the scene
are small pictures taken before the frame (docs/SCREENS.md), flat mirrors too (docs/MIRRORS.md).

Terrain, water and forests as parts of a scene or a film: `docs/LAND.md`. The
sections here are about how they are drawn.

## Terrain

`dai_render_terrain` takes a square heightmap (up to 4097 samples), four
material layers blended by an RGBA weight map (built from height and slope when
absent) and draws it as a quadtree of 16x16 grids. Vertices morph towards the
next coarser grid before a node changes level, so levels meet without cracks
and without popping. `dai_world_set_terrain` gives physics the same triangles.

### Layers, rock and snow (`include/dai_ground.h`)

Each layer has a colour map and, from `high` on, a normal map and a map of occlusion
and roughness. They are projected along the axes the ground faces. The size of a
repeat grows by four with the distance, at most to sixteen times: a slope far away
still shows a pattern, and no grid. Where two layers meet, what lies open in one
(occlusion) reaches into the other, so stones stand in the grass instead of a blur.

The rock layer can be broken (`relief`): walls of forty metres, blocks of ten,
weathering down to what a pixel shows, as noise in world space, so nothing repeats
and nothing blurs when the camera comes close. The noise also gives its slope, so
the normal is exact; differences between pixels would shimmer. What is level on the
broken rock is a ledge: the fourth layer grows there (`growth`), and snow lies there
as on every level ground (`snow`), more of it with the height. Summer and winter are
the same rock with other numbers. `low` and `medium` keep growth and snow and leave
out the relief.

## Mesh levels of detail

`dai_render_mesh_create_lods` takes up to `DAI_MAX_LOD_LEVELS` meshes, finest
first. Each instance picks a level from its projected height as a share of the
view (`screen_size`, strictly decreasing after level 0); `dai_render_lod_bias`
shifts all of them. Producing the levels (simplification) is not the
renderer's job. A level without any size, like the twigs of a far tree, costs no draw call.

While one level takes over from the next, from 15 % above its limit to 15 %
below, both are drawn: each in its share of a fine pattern, so every sample is
covered exactly once (`src/rhi_vulkan_lod.hpp`, `shaders/include/fade.glsl`). A picture
with fewer lines, like a screen or the mirror of the water, changes levels earlier. The
shares follow the distance, not time. In a film the pattern moves from sub-picture to
sub-picture and averages out. Objects, scattered copies, shadows and mirrors all use
it; only traced reflections show one level at a time. A film keeps fine levels longer
with `effects lod_bias=0.5` or a track on `fx.lod_bias`.

## Scattered copies

`dai_render_scatter_create` (dai_scatter.h) takes the places of one model once.
Per frame and per view (camera, mirror, each shadow map) the renderer drops
whole cells of about a hundred copies that lie outside, then single ones, and
gives each copy the level it has the size for. The change distance strays by
15 % from copy to copy, so no line runs through a forest, and the levels fade into
each other as above. Far away a copy is the
`far_part`, for scenes three crossed pictures of the model
(`src/land/far_card.cpp`): ten triangles. Its shadow comes from a
solid of the same outline, moved away from the sun by the width of the model;
otherwise it would shade the pictures inside it. The solid lets through as much
light per height as the model does, so a bare tree has a thin shadow far away too.

A cut-out surface (`cutout`, `foliage`) has its holes in every shadow map:
`shaders/shadow_holes.frag` reads the same picture and decides by the same rule
as the picture does (`include/cut_out.glsl`). Where a leaf is smaller than a
texel of the map, the share it covers becomes a pattern of texels that stands
still in the world. Solid casters keep the pass without a fragment shader.

## What a map of the sun draws

Only what can show in it (`ViewVolume` and `LodRule` in `src/rhi_vulkan_draw_list.cpp`):
casters whose shadow reaches a place that the camera or the water's mirror sees, no farther away
than the cascade is read, in the level its texels can show; nothing smaller than a
texel. A map is drawn again once a point of a caster has moved a quarter of a texel since
the last time (`src/rhi_vulkan_caster_trace.hpp`), so a merry-go-round two hundred
metres away costs one redraw in several frames. Colours and glow do not count. `perf` reports
`shadow_triangles`, the most a frame put into its maps.

## Glass

Glass is drawn after everything solid, from far to near. Thin panes are blended: the shader has
a second output that says how much of each colour stays (dual source blending). Glass that bends
light ends the pass once, copies picture and depth, halves the copy five times if some
of it is rough, and goes on in a second pass that reads the copy. Without such glass
neither copy nor images exist. Usage: docs/GLASS.md.

## Water

`dai_render_water` draws one horizontal lake: ripples, Fresnel, depth colour and
soft shore taken from the terrain's heightmap, sun shadow, a line of foam. `time`
comes from the host, so pictures are reproducible. One lake at a time; the camera
is expected above the surface.

`low` and `medium` scroll two normal maps and mirror the sky, `medium` also the
outline of the terrain. From `high` on there is one way for all reflections: the
scene is drawn again from under the surface (`rhi_vulkan_reflection.cpp`), with
glass and everything that glows, and `shaders/include/water_mirror.glsl` looks up
where a ray off the waves meets it. The depth of that picture says how far away
the mirrored thing is, so near and far things shift by the right amount. It covers
what the waves can reach: from the horizon down to well below the edge of the view.
Rays (`reflections`) do not take part.

The waves (`shaders/include/waves.glsl`) are noise without a repeat; `ripple_size`
sets their length, `flow` their way, `gusts` how much wind roughens them in patches.
What is smaller than a pixel scatters the lookups instead, which draws reflections
out into streaks. A `normal_map` of the host is used instead of them.

## Quality (`dai_render_quality`)

| | low | medium (default) | high |
|---|---|---|---|
| shadow filter | 3x3 | 5x5 | 5x5 |
| water mirrors | sky | sky and terrain silhouette | the scene, second pass at half size, full size at `ultra` |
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

Bloom, contact occlusion, traced reflections, live bounced light, spot light shadows, edge smoothing,
depth of field and night vision. `include/dai_effects.h` is the reference. They are
off until something asks for them; then every effect that is not named follows
the quality level:

| | low | medium | high | ultra |
|---|---|---|---|---|
| `occlusion` | - | SSAO | GTAO | GTAO |
| `reflections` (traced) | - | - | - | on |
| `denoise` (the grain of traced reflections in films) | on | on | on | on |
| `bounce` (live bounced light, docs/LIGHTING.md) | - | - | medium | high |
| `spot_shadows` | - | 2 lights, 1024 | 4 lights, 1024 | 4 lights, 2048 |
| `antialias` | - | FXAA | TAA | TAA |
| multisampling | 4x | 4x | TAA instead | TAA instead |
| `bloom` | - | on | on | on |
| `light_shafts` (only with fog) | - | - | on | on |
| `depth_of_field`, `night_vision` | - | - | - | - |
| `tone_curve` (`aces`, `film`, `neutral`) | aces | aces | aces | aces |
| `motion_blur` (0..1, what moves is smeared along its way) | - | - | - | - |
| `halation` (a redder glow, docs/POSTFX.md) | - | - | - | - |
| `vignette`, `grain`, `aberration`, `lids` (eyelids, docs/FILM.md) | - | - | - | - |
| `gamma`, `lift`, `contrast`, `saturation`, `warmth`, `tint`, `split_tone` (colour grade) | - | - | - | - |
| `lod_bias` (levels of detail, see above) | 1 | 1 | 1 | 1 |

The rows from `tone_curve` to the grade are a look, so no level switches them on (the last two of them are
the post chain, `docs/POSTFX.md`). Four ways to ask, all with
the same names:

| from | how |
|---|---|
| C | `dai_effects_parse("quality=high occlusion=ssao", &fx, &quality, ...)` or the struct, then `dai_render_quality`, `dai_render_effects` |
| scene file | the camera's `camera.effects` property (`camfx` line): `quality=high depth_of_field=on focus_distance=4` |
| behaviour | `fx.set({ quality: "high", night_vision: 0.4 })`, `fx.off()` returns to the scene's |
| `dai` / MCP | `effects="quality=ultra"` on `render.shot`, `render.sheet` and `perf`, for that call |

In a running game the later row wins, field by field. `enabled=off` switches all
of them off, a `look=` (docs/POSTFX.md) brings several at once, a `quality` alone switches the level's effects on.

A frame, in order:

1. shadow maps: sun cascades, then the spots and the point lamps with `light.shadow`
   nearest the camera, six maps for each of the latter
   (`rhi_vulkan_shadow_maps.cpp`; a map is only redrawn when its light moved or
   something in it moved visibly)
2. the depth of all solid meshes, then the scene in linear light, so each pixel
   is lit once; with `reflections` it follows rays from there
3. occlusion and light shafts at half size, blurred; composite of both;
   lens (depth of field, night vision) - `rhi_vulkan_effects.cpp`; motion blur -
   `rhi_vulkan_motion.cpp`
4. the glow of bright light, six halved pictures laid over each other -
   `rhi_vulkan_bloom.cpp`
5. tone mapping, which mixes in 4.5 % of that glow, then edge smoothing -
   `rhi_vulkan_antialias.cpp`
6. lines and UI, then the post chain (`docs/POSTFX.md`)

What to expect:

- Occlusion darkens the whole surface, not only its ambient light: this is a
  forward renderer and the two are no longer separate. Fog fades it out.
- Reflections and area lamps: see "Traced reflections" below.
- A spot shadow map covers cones up to 160 degrees. Parts of the lamp itself
  need `DAI_RI_NO_SHADOW` when they are more than 5 cm from the light.
- TAA shifts the camera by part of a pixel per frame and averages, also while it
  moves: the last picture is fetched from where each surface was. It replaces
  multisampling. It knows the way of the camera only: the old colours of objects
  are cut back to what is around them now, and dropped where a figure has left. With editor
  lines or a second view the frame falls back to multisampling and FXAA.
- One frame out of TAA is only FXAA. For a photo call `dai_render_still`, which
  draws as many as it takes (`render.shot` and `render.sheet` do). A camera that
  jumps more than a metre starts a new average by itself.
- A picture of a film is gathered from many frames (`dai_render_gather`): the
  scene moves on between them, each looks through another spot of the lens and
  beside another part of the pixel, and has its own noise. Their light is added
  up before the glow and the tone mapping, which run once. From four frames on
  there is nothing left for edge smoothing to do, from eight on no multisampling.
  Together they take twice the samples of a frame alone, not each of them all: shade in
  corners, light in the air, banks of fog and soft edges of shadows are looked at in a
  few other places by each (`samples_here` in `shaders/include/frame.glsl`). Reflections
  too faint to be worth a ray in every frame are sent by some of them for all, and of
  eight frames every second shows the water what the one before it has mirrored.
  What is left of the noise lies elsewhere in every picture (`dai_render_noise`), or it
  would stick to the screen like dirt while the camera moves.
- Motion blur: `motion_blur=0.5` leaves the shutter open for half of the time from
  one frame to the next, as a film camera does. Each pixel has a way since the last
  frame, from the camera and, for bodies, nodes and bending figures, from their own
  move (the host tells where they were, `dai_render_motion`; the game does so by
  itself). What moves is smeared along it, also over what rests beside it, up to an
  18th of the picture's height. Particles are drawn along their way at once: a dot is
  spread over it (`dai_particle.velocity`), a spark with `stretch` and the rain run the
  way they go in the picture, aslant when the camera travels. Water, smoke and flames
  have no way of their own. Frames of a gathered picture are smeared up to the next one,
  so a few of them leave no steps however fast something is. A camera that jumps is a cut
  and smears nothing.
- Depth of field blurs behind the focus only, between `focus_range` metres. With
  `fstop` it is a real lens: sharp in one plane, near things blur as well, and a
  long focal length more than a wide one. A gathered picture always has that one.

Milliseconds per frame at 1280x720 including the wait for the GPU, 24.12.2026.
Hall: moving camera, 150 frames. Scenes: `examples/graphics_target`, fixed
camera, 100 frames. Median of three runs, `before` and after in turns; `before`
is a6e6483: 4x multisampling at every level, one frame at a time, a copy of
every picture for the CPU. After: the RTX 3060 at 28bd2a5; the commit of the
iGPU runs was not noted, they were made on the branch shortly before. Both
scenes were sparse then; furnished they cost more: `examples/graphics_target/README.md`.

| Ryzen 7 5825U (Radeon iGPU) | low | medium | high | ultra |
|---|---|---|---|---|
| hall, before | 8.9 | 14.5 | 15.3 | 19.1 |
| hall | 3.8 | 7.9 | 6.8 | 9.9 |
| interior, before | 9.1 | 14.8 | 16.5 | 17.8 |
| interior | 4.0 | 8.5 | 6.9 | 7.2 |
| street_night, before | 10.6 | 17.9 | 24.7 | 31.8 |
| street_night | 4.4 | 9.4 | 10.0 | 14.1 |

`medium` costs more than `high` in the hall and indoors: it still shades with 4x
multisampling, `high` averages frames instead.

| RTX 3060 | low | medium | high | ultra |
|---|---|---|---|---|
| hall, before | 1.1 | 1.8 | 1.9 | 2.3 |
| hall | 0.4 | 0.8 | 0.9 | 1.2 |
| interior, before | 1.8 | 2.6 | 2.6 | 2.6 |
| interior | 0.4 | 0.9 | 0.9 | 0.9 |
| street_night, before | 2.3 | 3.4 | 4.2 | 4.9 |
| street_night | 0.6 | 1.1 | 1.4 | 1.8 |

`tests/test_effects.cpp` holds each of these, and that the picture without
effects is still the one from before they existed.

`build/hall_shot` (`tools/hall`) renders the test view and prints GPU time, also
per pass (`dai_render_gpu_pass`; `dai perf` answers with `gpu_pass_ms`).
For any project's scene, on Linux and on Windows (`dai.exe` comes from
`./build_win.sh && tools/build_runtime.sh windows`):

```sh
dai perf project=p scene=scenes/interior.daidalos ticks=60 width=1280 height=720 eye=[2.25,1.45,1.95] target=[-1.6,0.85,-1.2] fov=62 effects=quality=high
dai render.shot project=p out=shot.png eye=[2.25,1.45,1.95] target=[-1.6,0.85,-1.2]
```

### What each pass costs

GPU milliseconds at `high` on the Radeon iGPU, same runs as above, before -> after:

| pass | hall | interior | street_night |
|---|---|---|---|
| shadows | 0.82 -> 0.88 | 0.00 | 0.02 -> 0.00 |
| depth | - -> 0.09 | - -> 0.28 | - -> 0.23 |
| scene | 9.72 -> 2.49 | 10.82 -> 3.03 | 14.17 -> 4.70 |
| occlusion (GTAO) | 1.02 -> 1.18 | 1.01 -> 1.18 | 0.83 -> 0.92 |
| shafts | - | - | 3.89 -> 1.63 |
| surface (composite) | 0.40 -> 0.43 | 0.40 -> 0.44 | 0.43 -> 0.44 |
| bloom | 0.29 -> 0.30 | 0.29 -> 0.30 | 0.30 -> 0.30 |
| antialias (TAA) | 0.55 -> 1.11 | 0.88 -> 1.14 | 0.90 -> 1.19 |
| output | 0.85 -> 0.23 | 0.85 -> 0.24 | 0.87 -> 0.24 |
| copy for the CPU | 0.28 -> - | 0.27 -> - | 0.28 -> - |

At `ultra` in the hall the floor reflections make `surface` 2.6, the larger lamp
shadow maps make `shadows` 1.3.

Most of `scene` was code that ran for every pixel whether the material used it
or not. An optional feature belongs behind a bit of `ScenePassBits`: the bit
is a specialization constant, so a pipeline without it does not contain the
code. A branch is not enough - the registers it needs are reserved either way
and fewer pixels are worked on at once.

## Traced reflections

With `reflections` on, every lit surface sends a ray where it mirrors to, at any
slope, and shows what the ray meets, lit by the same code: also things behind the
camera, and mirrors in mirrors (two bounces). The direction is drawn from the
facets its roughness shows, so reflections blur with roughness and with distance.
Area lamps (`docs/LIGHTING.md`) send two more rays each: to a point of the lamp for
the soft shadow, and to where its reflection lies, so things in front hide it.

What a ray meets is found by the ray units of the card where it has some
(`VK_KHR_ray_query`; `dai_render_ray_units` tells). Any other card walks a tree of
boxes in the shader, and shows the same. Both ways start from the same triangles
(`src/rhi_vulkan_rays.hpp`) and differ in one file each, `shaders/include/ray_query.glsl`
and `ray_walk.glsl`. `DAI_RAY_UNITS=0` takes the walk on any card, to compare. A pipeline
without the effect does not contain any of it (`SCENE_RAYS` of `ScenePassBits`).

One ray per pixel and picture is grainy on rough things until TAA has averaged
some. `reflection_rays=4` sends four, at four times the price: for films, on top of
their `samples`. Where rays find nothing they take the reflection box around the
place, else the sky. Matt walls and cloth send none (`WORTH` in
`shaders/include/lighting.glsl`): what they mirror is too little and too blurred.

Noise must not change the brightness. So with rays TAA averages light instead of
display colours, and a lone glaring pixel is cut to its brightest neighbour before
tone mapping (`shaders/temporal.frag`, `tonemap.frag`).

A picture gathered from a few frames (a film) has only that many rays per pixel,
too few for rough metal and dark floors. `denoise` (on; `denoise=off` to compare)
filters the finished sum once (`src/rhi_vulkan_denoise.cpp`). With each frame it
notes how much the frames of a pixel disagree by chance, less what the shift of
the frames inside the pixel explains (`shaders/gather_spread.frag`). Afterwards a
pixel is averaged with those whose surroundings look the same within that noise
(`shaders/denoise.frag`). Where the frames agree there is no noise, and nothing
is changed. It needs eight frames (`samples=8`); fewer frames, games, pictures
without rays and pictures with rain are not filtered (rain is drawn with the
scene, and its streaks would pass for grain). It cannot bring back what no ray has
met: where a bright spot is hit by one ray in hundreds, `reflection_rays` still
helps. Frames of a moving camera differ at every edge: there it smooths a little
more than the grain.

GPU time at 1920x1080 on an RTX 3060, 25.12.2026, milliseconds, `ultra` before with
the mirrored picture on floors -> now with rays. `low`, `medium` and `high` stayed
within 1 % in all of these scenes and the hall.

| | `ultra` before | `ultra` | |
|---|---|---|---|
| laptop on a table | 2.2 | 8.8 | |
| the same under four area lamps | - | 35 | `high` 6.3, `medium` 5.3, `low` 3.0 |
| wet street at night | 4.3 | 27 | |
| furnished room | 2.0 | 50 | |

So `ultra` is for films, photos and strong cards; a game that wants its shadows
without the rays says `quality=ultra reflections=off`.

Rays do not know terrain, water, scattered copies, particles and glass: the first three
show up through reflection boxes, the others not at all. What they hit is shaded without its normal map.

## Never read mapped memory

Host visible buffers are often uncached: reading the instance buffer back to
hash it once cost 70 ms of a 90 ms frame. Keep a CPU copy; `build.sh` checks.

## Lamps

Up to 256. A grid of 32 x 32 cells lies over the ground around all of them and knows which
reach each cell (`src/rhi_vulkan_lamp_grid.hpp`), so a surface, a puff of smoke or a drop of rain looks
only at the lamps near it (`next_lamp` in `shaders/include/lamps.glsl`). A street with 57
lamps went from 8.9 to 6.8 ms on an RTX 3060, the picture stayed the same. Light in the air
crosses many cells and still looks at all of them. What costs is how many lamps overlap: keep `range` short.

## Graphics memory is written through one door

Whatever the GPU reads more than once - geometry, lights, joints, ray data - lives in memory
of the card that is not mapped, and `vk_upload` (`src/rhi_vulkan_upload.hpp`) copies it
there at the start of the next frame. Memory that is both mapped and on the card looks
simpler, but many cards have 256 MB of it. Once a level had more geometry than that,
the buffer landed in host memory without an error and every vertex crossed the bus: 11.8
instead of 4.9 ms on an RTX 3060. `build.sh` checks.

## Looking at it

`build/gorge_shot <out.png> [width height frames low|medium|high]` renders the
fixed test view (`tools/gorge`) and prints frame time, draw calls and
triangles. `build/hall_shot` is the indoor view for the effects.

# Lighting

Light in a scene comes from five places:

| what | where it is said | when it is computed |
|---|---|---|
| sun, lamps | light nodes | every frame, with shadows |
| surroundings: sky, ground, air, exposure | one line of text, the `environment` property | every frame |
| light thrown back by surfaces, glowing surfaces, skylight behind walls | `light.bake` | once, stored in `<scene>.light` |
| light on things that move | light probes, part of the same file | once |
| what smooth surfaces show | reflection boxes, `kind=reflection` | when the scene is loaded |

Without a `.light` file everything is lit by a flat sky/ground ambient, which is
fine outdoors at noon and wrong in every room.

## Surroundings

    dai scene.add name=World kind=empty \
        props='{"environment": "sky=0.4,0.6,0.9 ground=0.3,0.27,0.22 ambient=1.6 exposure=1.05"}'

`name=value` pairs separated by spaces, colours linear as `r,g,b`
(`include/dai_environment.h`): `sky`, `ground`, `ambient` (times both),
`exposure`, `shadow_extent` (metres around the camera the sun shadows), `fog`
(density), `fog_color` (also the colour of the horizon). The first node that has
one speaks for the scene. A scene that describes its surroundings and has no sun
node has no sun; a scene that says nothing gets a clear day with one.

A photographed sky is the quickest way to light that looks real:

    dai asset.import source=polyhaven id=wide_street_01 project=P      # docs/ASSET_LIBRARY.md
    environment: "sky_picture=library/polyhaven/wide_street_01/wide_street_01.hdr sky_turn=40 exposure=0.6"

`sky_picture` is a Radiance `.hdr` under `assets/` (longitude/latitude, its middle
faces -Z); `sky_turn` turns it against the clock seen from above, in degrees,
`sky_brightness` scales it. It is the background and what reflection boxes and
`light.bake` see. `sky` and `ground` come from it, `ambient` is 1 unless named, and
a sun in the picture lights the scene from where it stands. A sun node of the
scene replaces that one.

## Area lamps

    dai scene.add name=Softbox kind=light light=area size=[7,3.4,0] position=[0,6,1] look_at=[0,0,0] \
        intensity=30 props='{"light.color": [0.96,0.98,1]}'

A glowing rectangle that shines to its front: `size` is width and height in metres,
later `light.width` and `light.height` (scene, behaviour, film). `intensity` is that
of any lamp seen from far away; a larger lamp of the same intensity glows less and
throws softer shadows. Highlights have the lamp's shape, sharp or blurred by
`roughness`.

- `light.reflected` = 0 keeps the lamp's picture out of what is smooth; it still lights.
- The lamp itself is not in the picture. Put a glowing box there if it should be.
- Shadows at medium and high come from one shadow map, blurred by distance
  (at most as many as spots get). With the effect `reflections` they are traced:
  exact, for any number of lamps, and what stands in front of a lamp also hides its
  reflection.
- From Blender: an area light of P watts there has `intensity` P / (100 pi^2) where
  a unit here is 10 of its units, P / pi^2 at equal units.
- `light.bake` samples the whole rectangle.

**Fire**: `light.flicker` 0..1 lets any lamp burn unsteadily, the same way in every run;
`kind=fire` comes with one (docs/EFFECTS.md).

**Shadows of a point lamp**: `light.shadow 1` on a lamp of kind `point` (`dai_light.shadow`
from C). Without it the lamp shines through walls, which is what a small fill light should
do; `kind=fire` has it. The lamp looks around with six maps, so the renderer gives them to
the three such lamps nearest the camera (one at low and medium quality), besides the four
spots. The maps are drawn once and kept until something near the lamp moves; for that such a
lamp flickers in brightness only and does not sway. The edges are sharp: a soft shadow is
what area lamps are for. The first of these lamps takes 24 MB, all three 72 MB (four times
that at ultra; computed from the size of the maps).

## Glass that glows (`include/dai_glow.h`)

A node with `glow.enabled 1` wears its model as edge-lit glass. The model is flat
and faces +z; its solid parts become the glowing cores, bright along their outline,
its see-through parts the shells that let light out where they bend. Two area lamps
carry the light in front and behind, from the same brightness: a piece that lights
up also lights water, mist and snow. A track on `<Node>.glow.brightness` animates it.

| Property | |
|---|---|
| `glow.brightness` | 1 = as the colours say, 0 = off |
| `glow.body`, `glow.edge` | linear colour of the surface and along the outline; the lamps have the latter |
| `glow.reach`, `glow.sheet` | metres the light of the outline reaches inwards, and width of the sheet of light beside it; 0 = a share of the size |
| `glow.rim` | the shell's bevels compared to the core |
| `glow.front`, `glow.back` | strength of the two lamps, 0 = none |
| `glow.size`, `glow.range` | side of the lamps (0 = from the area of the front) and how far they reach, metres |

`node.asset` may name several objects or materials of one file, `mark.glb#left,left_core`: one node
per piece that lights up alone. Reflection probes are taken without glowing nodes.
Example: `examples/lake`. In C: `dai_glow_map()`, `dai_glow_lamps()` and `emissive_rim`.

## Dawn: painted sky and air (`dai_sky.h`, `dai_air.h`)

Nodes of the kinds `sky` and `air` (docs/LAND.md). In C, `dai_render_painted_sky` paints the sky from colour stops by height, one set towards
the sun and one for the rest, with streaks of cloud lit from below and stars.
`dai_render_air` adds what lies between mountains: haze that is thinner high up and
warmer towards the sun, and mist that lies in drifting banks from `fog_level` up
(`dai_render_ground_fog` gives its density and height). Lamps light the mist, also in
what water mirrors. Clouds, mist and waves depend on the `time` they are given and
nothing else: a film can jump to any moment (`tests/test_landscape.cpp`).

## Fog, rain, wet ground

Wind, storm and lightning behind one number: docs/SEA.md.

    environment: "fog=0.006 ground_fog=0.02 ground_fog_height=1.2 wet=1 rain=0.6"

`fog` thickens with distance. `ground_fog` is a layer: its density per metre at
y = 0, a third of it `ground_fog_height` metres above. From high quality on (or
with the effect `light_shafts=on`) the sun and the lamps light both, with the
shadows of what stands in the way.

`wet` (0..1) darkens what is porous, lays a smooth film over it and lets puddles
stand on level ground; `rain` (0..1) lets drops fall and draws rings into the
puddles. Both reach only what has nothing above it. Puddles show a reflection box
if there is one, and at ultra what rays find. In C: `dai_weather.h`.

## Baked light

    dai light.bake   project=P [scene=scenes/room.daidalos]
    dai light.status project=P         # fresh, stale or missing

`light.bake` lets light travel from surface to surface and writes light maps for
what stands still and a grid of light probes for the air. It bakes again only
when something it depends on has changed: shapes, places, colours, lamps, sky or
its own settings. `light.status` says so without baking, for a check or a build.
The same scene gives the same bytes on any number of cores.
A mesh that cannot be unwrapped (no area, too large for a page) stays lit live;
`light.bake` lists it under `skipped`.

Settings stay with the light, so the next bake uses them again:

| setting | default | |
|---|---|---|
| `density` | 10 | texels per metre; 20 for a small room seen up close |
| `samples` | 256 | rays per texel; more against blotches |
| `bounces` | 4 | |
| `probe_spacing` | 0 | metres; 0 picks one by the size of the scene |

What a node takes part in is up to `renderer.bake`: 0 decides by itself, 1 light
map, 2 probes only (still blocks and reflects), 3 nothing. By itself, a node gets
a light map unless it is cut out (leaves), has more than 20,000 triangles, moves
(`dynamic`, `kinematic`) or carries a behaviour. What moves is not in the light at
all, neither as a shadow nor as a reflection.

A lamp is drawn live and only its echo is baked, so it may flicker or be switched
off; the echo stays unless the lamp is in a group (below; live bounced light has
no baked echo either). `light.bake` = 1 on a lamp puts its direct light into the map
as well: soft shadows, no cost per picture for the maps' surfaces, but it must not
change while the game runs.

### Lamp groups

Lamps and glowing things with a `light.group` (else the `power.from` that feeds
them, docs/POWER.md) are baked each on their own: a layer of the light map and a
probe grid per group, at most 32. While the game runs a group burns as bright as
its lamps do now compared with the bake, so flicker, a blown fuse or a script take
the echo and the `light.bake` = 1 light with them, without baking again. A lamp
that is off (`light.enabled`) while baking is in no group.

Cost: 4 bytes per light map texel and 24 per probe for each group (`light.bake`
answers `group_bytes`), one texture read per pixel for each burning group that
reaches the surface, and the bake itself about once more per group. Group light
has no direction, so normal maps do not show in it.

An object that is moved after baking goes back to its own mesh and the probes.
`light.status` calls the light stale; the picture stays plausible until then.

Walls built from one piece look better than walls built from several: light is
smoothed within an object, not across two that meet. Cut the window out of the
wall (`csg.op`, docs/BLOCKOUT.md).

## Bounced light, live

    fx.set({ bounce: "high" })          effects="quality=high bounce=medium"

Light that surfaces throw on each other, computed while the game runs: lamps that
move, flicker or are switched off take their bounced light with them, a red wall
colours what stands beside it, and a closed room is as dark as its lamps leave it.
Nothing is baked. Rays go through the scene's triangles from a grid of probes, a
share of them in every picture; surfaces read the probes where they would use
the ambient light.

| `bounce` | probes | rays each | probes per picture |
|---|---|---|---|
| `off` | - | - | - |
| `medium` | 1 m apart, at most 24 x 8 x 24 | 24 | 1024 |
| `high` | 0.75 m apart, at most 32 x 12 x 32 | 32 | 3072 |

`auto` (the default) means medium at quality high, high at ultra, off below, and
off at every level without a graphics card of its own (integrated graphics,
software rendering). A game offers its player the three
values; `off` costs nothing and draws what was drawn without it.

The grid lies around the box of all meshes while that fits and follows the camera
where it does not. A lamp that changes arrives over a few pictures (a sixth of a
second in a room). A still picture and every picture of a film compute the whole
grid first, so they do not depend on what was drawn before.

**With baked light** (`light.bake`) nothing is counted twice: what has a light map
keeps it, and the map wins. Everything that reads probes (what moves, carries a
behaviour or has `renderer.bake` 2, particles) reads the live ones instead of the
baked ones.

Limits: terrain, water and see-through materials are not met by the rays, so they
throw no light and stop none (they still receive it). A wall stops light when a
probe line across it meets it; keep walls of a room thicker than a few
centimetres and without gaps. Point lamps without `light.shadow` shine through
walls, live and bounced.

## Reflections

    dai scene.add name=RoomReflections kind=reflection position='[0,1.3,0]' size='[5.2,2.6,4.4]'

Everything inside the box reflects a picture taken from its middle: mirrors,
metal, glass and floors, sharp or blurred by their `roughness`. Make the box as
large as the room, wall to wall, or the reflections of the walls are in the wrong
place; furniture is always a little off. Keep the middle clear, the picture is
taken there. Outdoors one box around the place does. Where boxes overlap the
smaller one counts, 16 at most.

Any node can carry a box, its property is `reflection.box`. The renderer takes the
pictures itself once the scene is loaded, a dozen small frames per box: 128, 256
or 512 pixels a side at low, medium or high. What moves or carries a behaviour is
not in them. A lamp that is switched later stays as it was in the reflection.

Outside every box a surface reflects the ambient light. The `reflections` effect
(at ultra, docs/RENDERING.md) follows rays instead and needs no box, except
for terrain and water.

## Units

Irradiance divided by pi: a white matte surface shows the value itself. A lamp of
intensity 1 gives 1 at one metre, straight on; 0 counts as 1, so switch a lamp with
`light.enabled` (it remembers its kind: a spot comes back as a spot). Glow (`emissive`) is on the same
scale. Then comes `exposure`, then the one tone mapping pass.

## Where it lives

`src/light/` (format, baker), `src/game/game_lights.cpp`, `game_baked_light.cpp`,
`game_reflections.cpp`, `src/agent/light_stage.cpp`, `src/rhi_vulkan_baked_light.cpp`,
`src/rhi_vulkan_reflection_probes.cpp`, `_take.cpp`, `_filter.cpp`, `src/rhi_vulkan_area_lamps.cpp`, `src/rhi_vulkan_rays.cpp`,
`src/light/photo_sky.cpp`, `src/game/game_sky.cpp`, `src/rhi_vulkan_sky.cpp`,
`shaders/include/baked_light.glsl`, `reflection_probes.glsl`, `sky.glsl`, `area_lamps.glsl`, `rays.glsl`.
Tests: `test_light_bake`, `test_area_lamps`, `test_glow`, `test_landscape`, `test_rays`, `test_baked_light`, `test_reflection_probes`, `test_sky`,
`tests/agent_light.py`.

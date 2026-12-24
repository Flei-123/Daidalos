# Lighting

Light in a scene comes from four places:

| what | where it is said | when it is computed |
|---|---|---|
| sun, lamps | light nodes | every frame, with shadows |
| surroundings: sky, ground, air, exposure | one line of text, the `environment` property | every frame |
| light thrown back by surfaces, glowing surfaces, skylight behind walls | `light.bake` | once, stored in `<scene>.light` |
| light on things that move | light probes, part of the same file | once |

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

## Baked light

    dai light.bake   project=P [scene=scenes/room.daidalos]
    dai light.status project=P         # fresh, stale or missing

`light.bake` lets light travel from surface to surface and writes light maps for
what stands still and a grid of light probes for the air. It bakes again only
when something it depends on has changed: shapes, places, colours, lamps, sky or
its own settings. `light.status` says so without baking, for a check or a build.
The same scene gives the same bytes on any number of cores.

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
off; the echo stays. `light.bake` = 1 on a lamp puts its direct light into the map
as well: soft shadows, no cost per picture for the maps' surfaces, but it must not
change while the game runs.

An object that is moved after baking goes back to its own mesh and the probes.
`light.status` calls the light stale; the picture stays plausible until then.

Walls built from one piece look better than walls built from several: light is
smoothed within an object, not across two that meet. Cut the window out of the
wall (`csg.op`, docs/BLOCKOUT.md).

## Units

Irradiance divided by pi: a white matte surface shows the value itself. A lamp of
intensity 1 gives 1 at one metre, straight on. Glow (`emissive`) is on the same
scale. Then comes `exposure`, then the one tone mapping pass.

## Where it lives

`src/light/` (format, baker), `src/game/game_lights.cpp`, `game_baked_light.cpp`,
`src/agent/light_stage.cpp`, `src/rhi_vulkan_baked_light.cpp`,
`shaders/include/baked_light.glsl`. Tests: `test_light_bake`, `test_baked_light`,
`tests/agent_light.py`.

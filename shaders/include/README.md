# shaders/include

GLSL shared by several stages, pulled in with
`#include "include/<file>"` (`GL_GOOGLE_include_directive`). Not compiled on
their own; `build.sh` compiles every `shaders/*.vert|*.frag`.

- `frame.glsl` - per frame uniforms, mirrors `FrameUBO` in `src/rhi_vulkan.hpp`
- `lamps.glsl` - the lamps as the host uploads them, and their reach
- `lighting.glsl` - shadow, lights, ambient and fog for every lit surface
- `shadow_maps.glsl`, `area_shadow.glsl` - shadows of sun, spots and area lamps out of their maps
- `area_lamps.glsl` - light and highlight of a glowing rectangle
- `baked_light.glsl`, `live_probes.glsl`, `probe_grid.glsl` - light map and probes; the live grid's reader and layout
- `light_rects.glsl` - where on the light map each mesh lies and how bright the lamp groups burn
- `lamp_glass.glsl` - the pattern of a torch's glass in its cone
- `rays.glsl`, `ray_surface.glsl`, `ray_sampling.glsl` - what a ray meets, what is there, and where to send it
- `ray_query.glsl`, `ray_walk.glsl` - how `rays.glsl` finds what a ray meets: by the ray units of the
  card (`-DRAY_UNITS`, `*.units.spv`), or by walking the tree of boxes on any other
- `tone_curve.glsl` - scene light to display colours and back, for `tonemap.frag` and `temporal.frag`
- `depth.glsl` - reversed depth: the near and far value, where nothing was drawn
- `history.glsl` - what the averaged picture remembers of the depth, for `fxaa.frag` and `temporal.frag`
- `fog.glsl` - haze, ground fog and banks of mist, for `lighting.glsl`, the sky and the effects
- `air_light.glsl` - what droplets throw towards the eye of sun and lamps, for `light_shafts.frag` and the water
- `gradient_noise.glsl` - noise without a repeat, with its slope
- `material.glsl` - maps and numbers of a material, for `mesh.frag` and `shadow_holes.frag`
- `cut_out.glsl` - which samples of a surface with holes are there, for the same two: a shadow has the holes of the picture
- `fade.glsl` - two levels of detail share the samples of a pixel, for `cut_out.glsl`
- `pyramid.glsl` - reading the levels of the bloom
- `particle.glsl`, `particle_light.glsl` - one particle as the host fills it, and the light it takes
- `smoke_shadow.glsl`, `hemisphere.glsl` - the sun behind smoke; light of sky and ground on a surface
- `charred.glsl` - burnt wood with embers in its cracks, for `mesh.frag`
- `rain_cover.glsl`, `wet.glsl` - what is open to the rain, and how wet surfaces look
- `sky.glsl`, `painted_sky.glsl`, `heaped_clouds.glsl` - the sky colour (sky pass and reflections); a painted dawn
- `terrain.glsl` - terrain uniforms and height lookup, mirrors `TerrainUBO`
- `broken_rock.glsl` - walls, blocks and ledges of a mountain, for `terrain.frag`
- `ground_maps.glsl` - pictures of the terrain's layers at a size that suits the distance, for `terrain.frag`
- `water.glsl` - water uniforms, mirrors `WaterUBO`
- `sea.glsl`, `sea_light.glsl` - waves that move the surface, and how it looks with foam; `water_ground.glsl` - the bed below
- `lightning.glsl` - bolt and lit clouds in the painted sky
- `waves.glsl`, `water_mirror.glsl` - waves of a lake, and what they mirror of the scene
- `sea_shape.glsl`, `water_rooms.glsl`, `underwater_look.glsl` - the sea as a shape, the boxes that keep it out, how water looks from inside (docs/DIVING.md)

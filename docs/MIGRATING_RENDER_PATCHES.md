# From the HOTEL render layer to Daidalos

The game HOTEL carries its own render layer: patches and shaders in
`hotel/render`, applied to a Daidalos checkout on every build. Its effects are
now part of the engine. This page says what replaces what, so the layer can be
deleted. It describes the copy of 2026-10-03; newer changes are not covered.

## Patches

| patch | replaced by |
|---|---|
| `10-dai_render-postfx-api` | `dai_effects` + `dai_render_effects()` for everything that needs depth or linear light, the engine's own `dai_postfx` for grain, vignette, aberration |
| `20-rhi_vulkan-state` | nothing to keep: `src/rhi_vulkan_effects.hpp` |
| `30-rhi_vulkan-postchain` | `src/rhi_vulkan_effects.cpp`, `_antialias.cpp`, `_lamp_shadow.cpp` |
| `40-rhi_vulkan_frame-passes` | `src/rhi_vulkan_frame.cpp`, `_shadow_maps.cpp` |
| `50-...-shadow-throttle.optional` | the shadow cache: a map is redrawn only when its light or a caster moved |

`render/defines.txt` and `DAI_HAVE_POSTFX` go with them.

## Shaders

| shader | replaced by |
|---|---|
| `post_ao.frag` | `occlusion.frag`, `noise_blur.frag` |
| `post_main.frag` | `surface_effects.frag` (occlusion, reflections), `lens.frag` (depth of field, Purkinje), `tonemap.frag`, `bloom_down.frag`, `bloom_up.frag`, `post_comp.frag` (vignette, grain, aberration) |
| `post_bright.frag`, `post_blur.frag` | the engine's files of the same name |
| `post_aa.frag` | `fxaa.frag`, `temporal.frag` |
| `mesh.frag`, `shadow.vert`, `sky.frag`, `particle.frag` | the engine's; see "Not taken over" |

The mode bits in `cam_pos.w` and `grid.w` and the spot matrix rebuilt in
`mesh.frag` are gone. Uniforms and bindings carry that now.

## `dai_postfx` of the layer, field by field

The struct has the same name in both but not the same fields.

| layer | engine |
|---|---|
| `enabled` | `dai_effects.enabled`, `dai_postfx.enabled` |
| `exposure` | `dai_render_exposure()` |
| `ao`, `ao_strength`, `ao_radius_m` | `occlusion`, `occlusion_strength`, `occlusion_radius` |
| `ssr` | `reflections` |
| `spot_shadow` | `spot_shadows`: up to four lights instead of one |
| `aa` | `antialias` |
| `dof`, `dof_focus_m` | `depth_of_field`, `blur_size`, `focus_distance`, `focus_range` |
| `purkinje` | `night_vision` (without the extra noise) |
| `quality` | `dai_render_quality()` |
| `bloom`, `bloom_threshold` | `bloom` (a switch), `bloom_strength` in `dai_effects`: made from linear light, so there is no threshold |
| `vignette`, `aberration` | same names |
| `grain`, `time` | `grain`, `frame_index`: a counter, so a replay gives the same grain |
| `grain_iso` | none |
| `dai_render_postfx_active()` | not needed; `dai_render_frame()` reports a failure |

A start that matches the layer's "high":

```c
dai_effects fx = {0};
int quality = DAI_QUALITY_HIGH;
dai_effects_parse("quality=high depth_of_field=on focus_distance=2.2", &fx, &quality, err, sizeof err);
dai_render_quality(r, quality);
dai_render_effects(r, &fx);
```

The strengths are not identical to the layer's. Expect to grade once more.

## Not taken over

Special cases of the game that would have to stay in its own shader or become
engine features first: the unlit print flag (8) and the view model flag (16),
per instance triplanar offsets, relief boost at grazing angles, detail normals,
the darkened band along floors and the hard hotspot of the torch. `motion_blur`
was accepted and ignored by the layer; the engine has no such field.

Glass and mirrors: give the room a reflection box (`docs/LIGHTING.md`) instead of
the shader's own test.

## Order of work

1. Update the engine checkout, delete `render/patch` and `render/defines.txt`.
2. Delete the shaders above from `render/shaders`, except `mesh.frag` if one of
   the special cases is still wanted. A kept `mesh.frag` has to be redone on the
   engine's current one: the uniform block, the light record and the second
   output differ.
3. Rewrite `apply_postfx()` in `src/hotel_render.cpp` with the table above.
4. Compare the same view before and after.

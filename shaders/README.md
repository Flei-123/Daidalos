# shaders

GLSL for the Vulkan backend. `build.sh` compiles every `*.vert` and `*.frag`
here to `.spv`; `tools/embed_shaders.py` links them into the binaries.
Shared code is in `include/`.

| files | draws |
|---|---|
| `mesh.*`, `shadow.vert`, `shadow_holes.frag` | instanced meshes and their shadow depth; that of what is cut out or changes its level of detail |
| `terrain.*` | heightmap terrain (also its shadow depth) |
| `water.*`, `sea.vert` | the lake; the same water when waves move it |
| `sky.*`, `particle.*`, `rain.*` | sky, particles, falling rain |
| `tonemap.frag` | the only exposure, tone curve and gamma |
| `occlusion.frag`, `light_shafts.frag`, `noise_blur.frag`, `surface_effects.frag`, `lens.frag` | render effects on the lit scene, before tone mapping |
| `motion_camera.frag`, `motion_things.*`, `motion_longest.frag`, `motion_smear.frag` | motion blur: the way of each pixel, the longest around it, the smear |
| `gather.frag` | adds a frame to a picture that is made of many |
| `gather_spread.frag`, `denoise_guide.frag`, `denoise.frag` | how much those frames disagree, and the grain filtered out where they do (`tests/test_denoise.cpp`) |
| `bloom_*.frag` | the glow of bright light, mixed in by `tonemap.frag` |
| `fxaa.frag`, `temporal.frag` | edge smoothing after it: within one picture, over many frames |
| `reflection_filter.frag` | reflection probes, blurred by roughness |
| `smoke_shadow.*` | how much sun smoke lets through |
| `screen_picture.frag` | a finished picture onto a display, flat or as a picture tube |
| `lines.*`, `ui.*` | overlays, untouched by tone mapping |
| `post.vert`, `post_comp.frag` | every full screen pass; the look on the finished picture |

Scene shaders write linear light.

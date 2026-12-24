# shaders

GLSL for the Vulkan backend. `build.sh` compiles every `*.vert` and `*.frag`
here to `.spv`; `tools/embed_shaders.py` links them into the binaries.
Shared code is in `include/`.

| files | draws |
|---|---|
| `mesh.*`, `shadow.vert` | instanced meshes and their shadow depth |
| `terrain.*` | heightmap terrain (also its shadow depth) |
| `water.*` | the lake |
| `sky.*`, `particle.*` | sky and particles |
| `tonemap.frag` | the only exposure, tone curve and gamma |
| `occlusion*.frag`, `surface_effects.frag`, `lens.frag` | render effects on the lit scene, before tone mapping |
| `antialias.frag` | edge smoothing after it |
| `reflection_filter.frag` | reflection probes, blurred by roughness |
| `lines.*`, `ui.*` | overlays, untouched by tone mapping |
| `post*` | post effects on the finished picture |

Scene shaders write linear light.

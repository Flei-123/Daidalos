# Materials and the Blender round trip

The goal of this document is one sentence: **getting art from Blender into
Daidalos should be an export, not a project.**

The usual pain (shader graphs that do not exist in the engine, baking sessions,
tangent conventions that disagree, colour spaces that silently shift) all comes
from the same root cause: the engine and the DCC tool try to share an
*authoring* model. They should share a *delivery* model instead.

---

## The rule

**Node graphs are an authoring tool. The engine consumes maps.**

Blender's Principled BSDF is not a node graph problem - it maps 1:1 onto the
glTF metallic-roughness model. So:

- if a material is Principled BSDF + textures + values -> **export, done**
- if a material uses procedural nodes (noise, gradients, mixes) -> **bake once**
  in Blender to a texture, then export. The bake is a Blender operation, not an
  engine feature, and it can be scripted.

That is the entire pipeline. There is no importer setting to get wrong.

---

## What a material is

Four maps and a handful of scalars - the glTF 2.0 metallic-roughness
model, which is also what Blender, Substance, Godot, three.js and Unreal's
import path all speak:

| slot | colour space | channels | comes from |
|---|---|---|---|
| **base colour** | sRGB | RGB + A | Base Color, Alpha |
| **ORM** | linear | R = ambient occlusion, G = roughness, B = metallic | Roughness, Metallic, baked AO |
| **normal** | linear | tangent space XYZ | Normal input |
| **emissive** | sRGB | RGB | Emission |

Scalars (`base_color`, `metallic`, `roughness`, `normal_strength`,
`occlusion`, `emissive`, `alpha_cutoff`) **multiply** their map. A
material can therefore be:

- pure numbers (no textures at all - red rough plastic is three floats),
- pure maps,
- or maps tinted by numbers.

A `.daimat` glows white unless it says `emissive_color R G B` (linear 0..1): `color` is
only what the surface reflects. A map in `emissive_map` is multiplied by both.

### Memory

Say what a texture is for (`dai_texture_use` in `include/dai_render.h`) and the
renderer does the rest. Surface maps are block compressed: colour and ORM as
BC7, normals as BC5, one byte per pixel instead of four, mips included. Fonts,
icons and other exact pictures stay RGBA8.

Compressing takes a tenth of a second per 1024 px map, so the result is kept in
the user's cache folder (`~/.cache/daidalos/textures`, `%LOCALAPPDATA%`; or
`DAI_TEXTURE_CACHE=<folder>|off`), named by a hash of the picture. The folder
trims itself at 2 GB and can be deleted at any time. A GPU without BC formats
gets RGBA8, as does everything after `dai_render_texture_compression(r, 0)`.
`dai perf` reports `texture_mb`.

A normal map keeps only x and y, z follows from them.

`transparency` (0..1, no map) lets light from behind through: about 0.95 for a
window, less for tinted glass. Such a surface is drawn after everything solid,
casts no shadow, keeps its reflections and is left out of `light.bake`. With a
`thickness` (metres) it bends what is behind it by `refraction`; `cracks` and `drops` go on
top: docs/GLASS.md. glTF brings it in as `alphaMode: BLEND` with an alpha below 1 or as
`KHR_materials_transmission`.

`slime` (0..1, not on glass) gives a surface the thick, wet, folded skin of docs/SLIME.md.

`translucency` (0..1, `dai_material_desc` and glTF's
`KHR_materials_diffuse_transmission`) is for thin leaves: that share of the sun's
scattered light comes out on the other side, so a wood against the sun glows
instead of turning black. The surface stays solid, casts its shadow and has next
to no gloss. Lamps and rays light the front only.

The `material` of a node covers the whole object, also a model with materials of its
own. `node.setStr(id, "material", "bulb.daimat")` changes it while the game runs; a part of
a model (`node.asset` `lamp.glb#glass`) is its own node for that.

A material of a model that is *named* like a `.daimat` of the project (`snow.daimat`) wears
that one. The snow on a roof is then the snow of the ground: same grain, no seam, one
texture for all models. Without such a file the model keeps the look it brought along.

`charred` (0..1, times the alpha of the ORM map, so a map can say where) is burnt wood:
sound wood scorches brown, turns black, splits into blocks of about four centimetres and
gets ash. From 0.6 on `embers` (a brightness, 0 = burnt out) glow in the cracks and breathe
with the time of the run. The blocks are computed, not a picture: they lie on the body in
metres and move along with it. Both stand in `.daimat`, in `dai_material_desc` and in the
`extras` of a glTF material; recipes have them per layer (docs/MODELLING.md). Embers are no
lamp, and reflections by rays and `light.bake` see the plain material.

A mirror is `metallic` 1 with a `roughness` below 0.1. What it reflects comes from the
scene, see `docs/LIGHTING.md`. `mirror` in an older file is ignored.

`dai_material_desc_default()` gives the neutral values, so a partially filled
description is never a broken one.

### Close up and far away

**Detail map** (`detail_map` in a `.daimat`, `detail_tex` in C): a second, finer
map that keeps a wall sharp when the camera is close. Linear; R and G lean the
normal, B brightens or darkens, 0.5 changes nothing. It repeats `detail_repeat`
times (default 8) within one repeat of the other maps and fades out by itself
with distance. A `.daitex` with `"detail": true` bakes one, `grit` is a ready one.
One extra sample, three when projected.

**`anti_tile 1`** shifts the maps from patch to patch, so a large floor shows no
repeat. For soil, rock, rust; it breaks bricks and tiles apart. Twice the samples.

**Anisotropic filtering** (8x) is always on where a GPU has it: a road seen at a flat
angle stays sharp. Software rasterizers go without, lavapipe can hang in it.

World projection hangs a picture upright and unmirrored on every wall.

### Picture files

PNG, JPEG and KTX2 fit every slot and are told apart by their bytes. A KTX2 in BC5
or BC7 that brings its mips goes to the GPU as it is; otherwise it is unpacked and
treated like a PNG. Not read: Basis and zstd supercompression, cube maps, other
formats - they are refused by name. The slot decides the colour space.

Photographed surfaces with their licence: `docs/ASSET_LIBRARY.md`.

### The UV transform

Two `dai_vec2` on the material, `uv_scale` and `uv_offset`:

```c
md.uv_scale  = { 4, 1 };      /* four repeats along U, one along V */
md.uv_offset = { t * 0.5f, 0 };
dai_render_material_update(r, mat, &md);   /* per frame, no new material */
```

`uv_scale` is per axis on purpose. A conveyor belt is long and narrow and needs
`4x1`; a single float cannot express that, which is what the first version got
wrong. The sampler wraps, so an offset of 1.0 is exactly one full repeat and the
value can grow forever without a modulo - though wrapping it keeps float
precision sane over a long session.

The same two values exist on `dai_render_instance`:

| | material | instance | result |
|---|---|---|---|
| `uv_scale` | 4,1 | 0,0 | 4,1 - the instance says nothing, the material wins |
| `uv_scale` | 4,1 | 2,2 | 2,2 - the instance overrides |
| `uv_offset` | 0.25,0 | 0.25,0 | 0.5,0 - offsets **add** |

Adding rather than overriding is the whole point of the offset: one belt
material, a hundred belts, each at its own phase, still one draw call because
nothing about the material changed. Tiling overrides instead, because two
objects wanting different tiling from the same material is a different object,
not a different phase.

It costs 16 bytes per instance in the vertex stream and one `vec4` in the push
constant block (80 of the guaranteed 128 bytes used), so there is no extra
buffer traffic and no extra descriptor set.

### Why ORM is one texture

Occlusion, roughness and metallic are single channel data. Shipping them as
three greyscale files wastes three samplers, three cache lines and three
uploads. glTF already defines the packing (G = roughness, B = metallic, and the
occlusion map's R), Blender's exporter already produces it, and the engine
reads it as one map. Nothing to configure.

### Why there are no tangents in the asset

Tangent vectors have to match the normal map's convention exactly, and every
tool disagrees about handedness. Daidalos builds the tangent frame in the
fragment shader from screen space derivatives instead. Costs a few ALU ops,
removes an entire class of "the normal map looks inverted on one axis" bugs,
and means a mesh with only position/normal/uv is always enough.

Normal maps are +Y up as in glTF: red leans along +u, green against +v. The UV
path and the world projection agree on that; `tests/test_normal_map.cpp` holds
both to it, also in the water's mirror image.

### Colour space is not the artist's problem

`dai_render_texture_create(..., srgb)` picks `VK_FORMAT_R8G8B8A8_SRGB` or
`..._UNORM`. Decoding happens in the sampler, in hardware, before filtering -
which is also the only correct place for it. The importer knows which slot is
which, so base colour and emissive get sRGB, ORM and normal get linear, and
nobody has to remember.

Visual test 14 checks exactly this: the same bytes uploaded as sRGB must render
darker than uploaded as linear.

---

## The round trip, concretely

```bash
# in Blender: File > Export > glTF 2.0 (.glb), defaults are fine.
# headless, which is how the test fixture is produced:
blender --background --python tools/make_testscene.py

# in the engine:
DAI_SHADER_DIR=shaders ./build/model_viewer scene.glb 4 /tmp
```

```c
dai_model *m = dai_gltf_load(renderer, "scene.glb", err, sizeof(err));
dai_render_instance inst[512];
uint32_t n = dai_model_instances(m, inst, 512, offset, rotation, scale);
dai_render_frame(renderer, inst, n);
```

What crosses the boundary: meshes (indexed triangles, position/normal/uv),
materials, PNG textures (embedded in the GLB or beside the .gltf), and the node
hierarchy flattened to world space TRS.

`tests/test_gltf.cpp` runs against a GLB **Blender actually exported** - five
objects, five materials, a packed colour grid texture, a non uniformly scaled
ground plane - and checks node count, material count, triangle count, that Y is
up after Blender's Z-up conversion, that the 12x scaled plane kept its scale,
that the separate .gltf + .bin + external PNG variant agrees with the GLB, and
that the frame actually changes when the model is drawn.

---

## Deliberate limits

- **No Basis Universal, WebP or supercompressed KTX2.** Such a map yields a
  white texture and a working material, never a failed load.
- **No skinning, morph targets or animation yet.** They parse past cleanly.
- **Shear does not survive.** A node's world matrix is decomposed to
  translation/rotation/scale; Blender does not export shear, and an instance
  transform has nowhere to put it.
- **One UV set.** `TEXCOORD_0` only.

---

## When you really do need a custom shader

Particles can bring one: `assets/shaders/<name>.glsl` as `emitter.look`
(docs/EFFECTS.md, "Shaders of your own"). A shader per surface material is not built
yet; it would be a fragment shader on that one material, not a node graph, so the rest
stays data.

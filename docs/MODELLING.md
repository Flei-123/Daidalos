# Modelling without Blender

A model is a **recipe**: one JSON file with a skeleton, parts, materials and
clips. Building it writes a `.glb` the engine (or any glTF viewer) loads, plus a
JSON report with a mesh check per part.

An agent does all of it with the agent tool (parameters: `docs/AGENT_API.md`):

```
build/dai model.build  '{"recipe":"examples/models/dragon.json","out":"/tmp/dragon.glb"}'
build/dai model.render '{"model":"/tmp/dragon.glb","out":"/tmp/sides.png"}'
build/dai model.render '{"model":"/tmp/dragon.glb","out":"/tmp/flap.png","clip":"flap"}'
build/dai model.render '{"model":"/tmp/dragon.glb","out":"/tmp/head.png","focus":[0,2.6,2],"radius":0.8}'
build/dai model.check  '{"model":"/tmp/dragon.glb"}'
```

From code: `dai_modelling_build()` / `dai_modelling_check_file()`
(`include/dai_modelling.h`). Units are metres, **Y up, the model faces +Z**,
angles are degrees.

## Work loop for an agent
1. Write the recipe. Start coarse (large `cell`, `"bake": {"size": 256, "ao_rays": 0}`).
2. Build, **look at the pictures**, adjust positions and radii.
3. Read the report: `parts[].check` must be `clean` (no holes, no non manifold
   or flipped edges); locations say where to fix.
4. Raise the texture size and add LODs for the final build.

UVs are only final in the `.glb`, so `model.check` is what reports them:
`stretched_uv` lists distorted mappings; `collapsed_uv_triangles` counts
triangles without UV area, which is expected for colour ramp materials (their
UVs are a lookup) and a defect anywhere else.

## Top level
```json
{ "name": "dragon", "skeleton": [...], "materials": {...}, "parts": [...], "clips": [...],
  "bake": { "size": 1024, "ao_rays": 16 }, "lods": [0.5, 0.2] }
```

**skeleton** - `{ "name", "parent", "pos": [x,y,z], "radius" }`, parents first.
Every `*_l` joint gets a mirrored `*_r` twin automatically. Joints have no
rotation in the bind pose, so clip rotations are about model axes.

## Parts
| key | meaning |
|---|---|
| `name`, `material` | |
| `shape` or `shapes` | one or several shapes (each may override `material`, `triangles`) |
| `at`, `rotate`, `scale` | placement |
| `displace` | `[{ "pattern": "fbm"\|"ridged"\|"cells", "scale", "amount", "octaves", "seed" }]` along normals |
| `spiral` | instances around Y: `count`, `height`, `radius`, `scale`, `pitch` (each `[first,last]`), `angle_step`, `jitter`, `seed` |
| `mirror` | adds the twin across x = 0, weights move to the twin joints |
| `triangles` | budget; the detail stays in the normal map |
| `bind` / `rigid` | joints that may move it (twins included) / one joint it follows |

## Shapes
| type | fields |
|---|---|
| `box` `cylinder` `stairs` `arch` `wedge` | `size`, `segments`, `steps`, `thickness`, `csg: [{op, shape, at}]` - the blockout shapes |
| `loft` | `path` (points and/or joint names), `radius` (number, `[[at,r]]` or `[[at,rx,ry]]`), `rings`, `segments`, `twist` |
| `lathe` | `profile: [[radius,height]]`, `segments` |
| `sdf` | `cell`, `blend`, `nodes: [{shape: sphere\|capsule\|ellipsoid\|box, op: union\|subtract\|intersect, smooth, ...}]` |
| `body` | like `sdf`, plus a tapered capsule along every bone; `bones` picks joints (the bone ending there), `thickness` scales |
| `membrane` | `ribs` (two or more paths), `rows`, `columns`, `thickness`, `sag`, `scallop` |
| `scatter` | `element: needle\|cone\|leaf`, `path`/`paths`, `count`, `length`, `width`, `flatten`, `angle`, `scale`, `droop`, `jitter`, `direction`, `on_surface` (sit on the parts built before), `span`, `seed` |

`loft`, `lathe` and the blockout shapes accept `modifiers`: `bevel`,
`subdivide`, `solidify`, `array`, `mirror` (see `docs/BLOCKOUT.md`).

## Materials
`{ "color", "roughness", "metallic", "layers": [...] }`. Layers apply in order.
What a surface looks like is a `.daitex` graph (`docs/DAITEX.md`), a layer only
says which one and where; there is no other way to draw a pattern.

| layer key | |
|---|---|
| `texture` | a template's name, or a `.daitex` path relative to the recipe |
| `tile` | metres one repeat covers (default: the graph's `tiling_m`); the depth scales with it |
| `along` | axis the texture's top points to, `x` `y` `z` (default `y`) |
| `relief` | times the depth of the graph |
| `tint`, `color`, `roughness`, `metallic` | tint multiplies the texture's colour, the others replace; without a texture they are the layer |
| `strength`, `mask` | how much and where: `mask: { up: [lo,hi], height: [lo,hi], noise_scale, noise }`; `up` is the normal's y, reverse the pair for undersides |

A photographed surface works the same way: `asset.import ... graph=true` writes a
`.daitex` for it (`docs/ASSET_LIBRARY.md`).

Textures are projected along the three axes in the bind pose and blended by the
normal, so there are no seams and no UVs to care about. A graph with an
`emissive` output gives the model an emissive map.

`{ "gradient": [colour, ...], "roughness", "emissive" }` is not baked: foliage,
teeth, eyes. The ramp runs from the base of each element to its tip.

## Clips
`{ "name", "duration", "mirror": true, "tracks": [...] }`. A track names a
`joint` and has `keys: [[time, rx, ry, rz]]`, or `wave: { axis, degrees,
phase, bias, harmonic }` (or a list of waves), and/or `move: { axis, metres,
phase }`. Tracks on `*_l` joints are mirrored to `*_r`.

## Output
Parts with layered materials share one atlas (one draw call), each gradient
material is one more. LODs are in the
same file (glTF extension `MSFT_lod`, same materials) and the engine switches
between them by itself: up to three, each ratio smaller than the one before.

## Limits
- The maps have no alpha: foliage is geometry, not cards.
- No sculpting, no hand painted textures, no retopology by hand.
- Textures are projected along the axes: scales point along one axis and do not
  follow a bent neck.
- Determinism holds per build (same binary, same machine architecture).

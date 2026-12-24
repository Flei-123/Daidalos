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
| `copies` | the part again at other places: `[[x,y,z], { "at", "rotate", "scale" }]` - wheels, table legs; runs after `at`/`rotate` and `spiral` |
| `like` | name of an earlier part; whatever this part does not say itself comes from there |
| `triangles` | budget; the detail stays in the normal map |
| `bind` / `rigid` | joints that may move it (twins included) / one joint it follows |
| `follow`, `reach` | names of earlier parts: where this one touches them (within `reach` metres, default 0.1) it takes over their skin weights, so no gap opens in motion - a wing's skin on its arm, claws on toes |

## Shapes
| type | fields |
|---|---|
| `box` `cylinder` `stairs` `arch` `wedge` | `size`, `segments`, `steps`, `thickness`, `csg: [{op, shape, at}]` - the blockout shapes |
| `loft` | `path` (points and/or joint names), `radius` (number, `[[at,r]]` or `[[at,rx,ry]]`), `rings`, `segments`, `twist`; `closed` joins the end to the start (piping, a ring); `on_surface` with `direction` and `lift` lays the path onto the parts built before (trim, belts) |
| `lathe` | `profile: [[radius,height]]`, `segments`; `closed` joins the profile's end to its start (a tyre) |
| `sdf` | `cell`, `blend`, `nodes: [{shape, op: union\|subtract\|intersect, smooth, mirror, ...}]`, see below |
| `body` | like `sdf`, plus a tapered capsule along every bone; `bones` picks joints (the bone ending there), `thickness` scales |
| `membrane` | `ribs` (two or more paths), `rows`, `columns`, `thickness`, `sag`, `scallop`; `fronts`: one entry per panel, `null` or the path its root edge follows (an arm bent at the elbow) |
| `scatter` | `element: needle\|cone\|leaf`, `path`/`paths`, `count`, `length`, `width`, `flatten`, `angle`, `scale`, `droop`, `jitter`, `direction`, `on_surface` (sit on the parts built before), `span`, `seed` |

**Nodes of `sdf` and `body`.** `mirror: true` adds the twin across x = 0. A
place is `[x,y,z]`, a joint's name, or `["joint", x,y,z]` for a spot that far
from the joint.

| node | fields |
|---|---|
| `sphere` `ellipsoid` `box` | `at`, `radius` / `radii` / `half`, `round`, `rotate` |
| `capsule` `cylinder` | `a`, `b`, `radius`, `radius_end` (capsule), `round` (cylinder) |
| `muscle` | `a`, `b`, `radius`: thick in the middle, nothing at both ends |
| `hull` | a body from its cross sections: `stations: [{ "at", "outline": [[a,b], ...] }]`, `axis`, `half`, `inflate` |

A `hull` is the block for cars, boats, bottles, shoes. The outlines stand across
`axis` (`z`: points are x,y; `x`: z,y; `y`: x,z), all with the same number of
points, and change smoothly from station to station. A third number 1 makes a
point a corner. `half` outlines run from the lower to the upper middle and are
mirrored. Subtract a flat hull to cut an opening of any outline (a window), and
use the same hull with a negative `inflate` for the glass behind it:
`examples/models/coupe.json`.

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
| `along` | axis the texture's top points to, `x` `y` `z` (default `y`), or a list of paths (points, joints) the pattern follows: `[["tail", "hip", "neck", "head"]]`, top towards the end; `_l` paths bring their twin |
| `relief` | times the depth of the graph |
| `tint`, `color`, `roughness`, `metallic` | tint multiplies the texture's colour, the others replace; without a texture they are the layer |
| `raise` | metres this layer lies higher, negative digs in (a panel gap, a seam); goes to the normal map |
| `strength`, `mask` | how much and where; all conditions of a mask multiply |

| mask key | |
|---|---|
| `up` | `[lo,hi]` of the normal's y; reverse the pair for undersides |
| `height` | `[lo,hi]` in metres |
| `noise_scale`, `noise`, `seed` | patches of that size |
| `within`, `soft` | a box `[[x,y,z],[x,y,z]]` that fades out over `soft` metres |
| `lines` | near lines: `{ paths, width, soft, smooth, mirror, axis }`. With `axis` they are drawn onto the body from that direction (panel gaps), without it they lie in space (a seam, a vein beside a bone) |

A photographed surface works the same way: `asset.import ... graph=true` writes a
`.daitex` for it (`docs/ASSET_LIBRARY.md`).

Textures are projected along the three axes in the bind pose and blended by the
normal, so there are no seams and no UVs to care about. A graph with an
`emissive` output gives the model an emissive map.

`{ "gradient": [colour, ...], "roughness", "emissive" }` is not baked: foliage,
teeth, eyes. The ramp runs from the base of each element to its tip.

## Clips
`{ "name", "duration", "mirror": true, "tracks": [...] }`. A track names a
`joint` and has `keys: [[time, rx, ry, rz]]`, or `cycle: [[u, rx, ry, rz]]`
(poses at u = 0..1 of the clip, joined smoothly, the last back to the first), or `wave: { axis, degrees,
phase, bias, harmonic }` (or a list of waves), and/or `move: { axis, metres,
phase }`. Tracks on `*_l` joints are mirrored to `*_r`; with
`"twin_phase": 0.5` the twin runs half a clip ahead, which makes steps of a
swing.

## Output
Parts with layered materials share one atlas (one draw call), each gradient
material is one more. LODs are in the
same file (glTF extension `MSFT_lod`, same materials) and the engine switches
between them by itself: up to three, each ratio smaller than the one before.

## Limits
- The maps have no alpha: foliage is geometry, not cards.
- No sculpting, no hand painted textures, no retopology by hand.
- Without `along` paths a texture is projected along the axes and does not follow a bent body.
- Determinism holds per build (same binary, same machine architecture).

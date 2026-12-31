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
  "growths": {...}, "bake": { "size": 1024, "ao_rays": 16 }, "lods": [0.5, 0.2] }
```
`"raise"` (metres, default 0) and `"scale"` (default 1) place the finished
model with its bones and clips: first up, then larger. Everything inside the
recipe keeps its own metres. A tall variant of a small figure says only that.

**skeleton** - `{ "name", "parent", "pos": [x,y,z], "radius" }`, parents first.
Every `*_l` joint gets a mirrored `*_r` twin automatically. Joints have no
rotation in the bind pose, so clip rotations are about model axes.

A long chain (arm, tail, vine) is one entry: `{ "chain": "arm", "parent", "pos",
"to", "joints": 25, "radius": [0.14, 0.02] }` makes `arm0` ... `arm24` evenly from
`pos` to `to`. In a `loft` path, `"arm*"` stands for the whole chain.

## Parts
| key | meaning |
|---|---|
| `name`, `material` | |
| `shape` or `shapes` | one or several shapes (each may override `material`, `triangles`) |
| `at`, `rotate`, `scale` | placement |
| `displace` | `[{ "pattern": "fbm"\|"ridged"\|"cells", "scale", "amount", "octaves", "seed" }]` along normals |
| `spiral` | instances around Y: `count`, `height`, `radius`, `scale`, `pitch` (each `[first,last]`), `angle_step`, `jitter`, `seed` |
| `keep` | share of the `spiral` that is there, each copy at its height: a lighter version of the same tree |
| `levels` | `[first, last]` level of detail it is drawn in, 0 = the full model; see Output |
| `mirror` | adds the twin across x = 0, weights move to the twin joints |
| `copies` | the part again at other places: `[[x,y,z], { "at", "rotate", "scale" }]` - wheels, table legs; runs after `at`/`rotate` and `spiral` |
| `like` | name of an earlier part; whatever this part does not say itself comes from there |
| `triangles` | budget; the detail stays in the normal map |
| `bind` / `rigid` | joints that may move it (twins included) / one joint it follows |
| `soften` | rounds of evening out the skin weights, default 6; each carries them about one triangle further, so a short limb of a coarse mesh wants 1 to 3 |
| `shades` | `false`: darkens nothing in the baked occlusion. For a limb that swings away from the body it rests on, or its shadow stays behind on the body as a black patch |
| `follow`, `reach` | names of earlier parts: where this one touches them (within `reach` metres, default 0.1) it takes over their skin weights, so no gap opens in motion - a wing's skin on its arm, claws on toes |

## Shapes
| type | fields |
|---|---|
| `box` `cylinder` `stairs` `arch` `wedge` | `size`, `segments`, `steps`, `thickness`, `csg: [{op, shape, at, rotate}]` - the blockout shapes; a cylinder stands along y, `rotate: [90, 0, 0]` drills through a wall |
| `loft` | `path` (points and/or joint names), `radius` (number, `[[at,r]]` or `[[at,rx,ry]]`), `rings`, `segments`, `twist`; `closed` joins the end to the start (piping, a ring); `on_surface` with `direction` and `lift` lays the path onto the parts built before (trim, belts) |
| `lathe` | `profile: [[radius,height]]`, `segments`; `closed` joins the profile's end to its start (a tyre) |
| `sdf` | `cell`, `blend`, `nodes: [{shape, op: union\|subtract\|intersect, smooth, mirror, ...}]`, see below |
| `body` | like `sdf`, plus a tapered capsule along every bone; `bones` picks joints (the bone ending there), `thickness` scales |
| `membrane` | `ribs` (two or more paths), `rows`, `columns`, `thickness`, `sag`, `scallop`; `fronts`: one entry per panel, `null` or the path its root edge follows (an arm bent at the elbow) |
| `branches` | the wood of a `growth` as tapering tubes: `thickness` `[from, to]` picks branches by the radius they begin with, `sides` `[thick, thin]`, `ring` (metres). With `load` (metres) it is what lies on that wood instead, only where it is level enough: snow, moss |
| `scatter` | `element: needle\|cone\|leaf\|blade\|card`, `path`/`paths` or a `growth` with the `thickness` to sit on, `count`, `length`, `width`, `flatten`, `angle`, `scale`, `droop`, `jitter`, `direction`, `on_surface` (sit on the parts built before), `flat` (left and right of the path in turn, level with it: needles on a twig, twigs on a bough), `lying` (flat on the ground, heads any way round: leaves, gravel), `stray` (metres off the path), `sink` (share of its length an element begins behind the path: large cards that stay inside the crown), `round` (0..1: lit like the crown they make up, not one by one), `picture` (number or list, which picture of the cutout), `span`, `seed`; a `blade` is a leaf seen from close up: `rows` pieces along it, `bulge` (where it is widest), `bend` and `fold` in degrees; a `card` is four triangles that carry a `cutout` material, base at the bottom of its picture, front side up |
| `fur` | tufts out of the skin of the earlier parts named in `on`: `element: card\|needle`, `count` (over the whole skin, before the mask), `length`, `width`, `lift` (degrees off the skin), `jitter`, `comb` (the way it lies) and/or `away` (a point it is brushed away from), `mask` (where it grows, as in a material), `picture`, `seed`. Nothing grows below another part or into one; give the part `follow` with the same names |
| `plate` | a flat outline with depth, front to +z: `outline: [[x, y, corner radius], ...]` (hollows allowed, no holes), `depth`, `rim` (radius of its rounded edge), `rim_steps`, `inset` (all sides moved inwards: a gap, a core inside glass) |
| `text` | words as solid letters, front to +z, feet on y = 0: `text` (`\n` starts a row), `font` (a .ttf/.otf, path from the recipe), `height` of a capital, `depth`, `rim`, `rim_steps`, `inset`; `tracking` and `leading` (shares of the height added between letters and rows), `align` (left, middle, right), `arc` (radius the row bends around, middle up). Leave signs without `lods`: thinning out drops whole letters |
| `cushion` | `size` (the thinnest side is what the filling lifts), `cell`, `fullness` (cloth per metre of size, 1.04), `seam`, `rim`, `fill`, `taper`, `piping` (radius of the welt), `steps`, `seed` |
| `drape` | `size: [w, l]`, `cell`, `cell_across`, `thickness`, `steps`, `seed`, `floor`, `fullness`, and one of: `folds: {count, depth, jitter}` hangs from y = 0 downwards (a curtain), `on_surface` with `from` and `turn` falls onto the parts built before (a blanket, a table cloth) |

`cushion` and `drape` are not drawn but simulated: threads, weight, filling, what
lies below. Wrinkles come from cloth that is longer than its place, so ask for
them with `fullness` and `seam`. The same recipe always falls the same way.
Examples: `examples/models/room/sofa.json`, `curtain.json`.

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

## Growths
Branches that grow by themselves towards free places in a crown, for trees,
bushes, roots and dead wood. A growth is drawn by `branches` and carries a
`scatter`, so wood, leaves and snow stand on the same skeleton.
```json
"growths": { "tree": {
  "stems": [[[0,-0.4,0], [0.1,5,0], [0,12,0.3]], [[0.05,3,0], [2,6,1]]],
  "crown": [{ "at": [0,10,0], "radii": [3,3,3] }, { "at": [2,7,1], "radii": [2,2,2] }],
  "places": 1500, "hollow": 0.5, "gaps": 0.3, "gap_size": 1.7,
  "step": 0.33, "reach": 5, "clear": 0.6, "bare": 0.2, "lift": 0.12, "crooked": 0.3,
  "radius": [0.36, 0.005], "flare": 0.7, "seed": 5 } }
```
| key | |
|---|---|
| `stems` | paths that are given; one that begins at another forks from it |
| `crown` | balls the branches fill. Several, of different size and height, make the uneven outline; one makes a lollipop |
| `places`, `hollow` | how many places pull at the wood, and the share of each ball inside that has none |
| `gaps`, `gap_size` | share of the crown that stays empty, and how large the gaps are in metres |
| `step`, `reach`, `clear` | metres: a piece of wood, how far a place pulls, how near it counts as taken (not below `step`) |
| `bare` | share of each stem without branches |
| `lift`, `crooked` | upwards pull, and how much every step strays |
| `radius`, `flare` | `[foot, tip]`; between them a branch is as thick as what it carries. `flare` widens the foot |

Another tree of the kind is a recipe `like` the first with other stems, crown and
seed (`examples/models/trees/beech_b.json`). Its winter takes over that wood by
file: `"growths": { "tree": { "like": "beech_b.json" } }` (`beech_b_snow.json`).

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
| `tint`, `color`, `roughness`, `metallic` | tint multiplies the texture's colour, the others replace; without a texture they are the layer, and a tint alone is a film that darkens what is below |
| `raise` | metres this layer lies higher, negative digs in (a panel gap, a seam); goes to the normal map |
| `charred` | 0..1, how far the wood is burnt there: blocks, ash, from 0.6 on alight; 0 keeps a layer on top, like snow, clean. How bright the cracks glow is the material's `"embers"`, one number for all layered materials of a model (docs/MATERIALS.md) |
| `strength`, `mask` | how much and where; all conditions of a mask multiply |

| mask key | |
|---|---|
| `up` | `[lo,hi]` of the normal's y; reverse the pair for undersides |
| `height` | `[lo,hi]` in metres |
| `noise_scale`, `noise`, `seed` | patches of that size |
| `within`, `soft` | a box `[[x,y,z],[x,y,z]]` that fades out over `soft` metres |
| `pieces` | `{ "texture", "tile", "along", "share", "soft" }`: paint that comes off in flakes instead of fading. The other conditions say how much is gone, the picture (a `.daitex`, its brightness) which pieces go first, the dark ones. `share`: up to which brightness pieces are gone where all conditions are met, 0 = none, 1 = all; how much paint that takes is up to the picture (`park_kit/textures/flakes.daitex`) |
| `worn` | where the shape lets rust, dirt or water sit, see Weathering |
| `lines` | near lines: `{ paths, width, soft, smooth, mirror, axis }`. With `axis` they are drawn onto the body from that direction (panel gaps), without it they lie in space (a seam, a vein beside a bone) |

### Weathering
Rust spread evenly over a body looks like the spots of a cow. It sits where parts meet, on edges and at the
foot, and runs down from there. A material gets that ready made, on top of its own layers:

```json
"paint": { "color": [0.52, 0.53, 0.48], "roughness": 0.5,
           "weathered": [{ "with": "rust", "amount": 0.7 }, { "with": "oil", "amount": 0.3, "seed": 4 }] }
```

`with` is `rust`, `wet` or `oil`; `amount` 0..1; `size` times all its lengths (0.3 for a lamp, 2 for a
ship); another `seed` puts it elsewhere. The presets are plain layers in `src/modelling/weathering/`; a
recipe can write its own with the same mask:

| `worn` key | |
|---|---|
| `joints` | `[metres, 0..1]`: around other bodies of the model (a weld, a flange, a screw) and in inner corners; 0.12 m at most |
| `edges` | `[metres, 0..1]`: along outer edges |
| `foot` | `[metres, 0..1]`: from the lowest point of the model up, at most a quarter of its height |
| `runs` | `{ "length", "width", "spacing", "wander", "amount" }`: trails that start under joints and edges and follow the surface down |
| `everywhere` | 0..1, what falls on open ground |
| `uneven`, `patch`, `seed` | 0..1, how much some places get and others not, and the metres of such a place; trails hang under the places that got much |

The sources add up. With `pieces` (texture `flakes`) they come off in flakes instead of fading; three layers with a falling
`share` give the stained rim, the bare metal and the rust. A weld is a thin ring or box of its own:
without it nothing marks the seam. Two bodies count as separate when they share no points.

A photographed surface works the same way: `asset.import ... graph=true` writes a
`.daitex` for it (`docs/ASSET_LIBRARY.md`).

Textures are projected along the three axes in the bind pose and blended by the
normal, so there are no seams and no UVs to care about. A graph with an
`emissive` output gives the model an emissive map.

A gradient material may be named like a `.daimat` of the project (`"snow.daimat"`): the model
wears that one there and its own colours elsewhere (docs/MATERIALS.md).

`{ "gradient": [colour, ...], "roughness", "emissive" }` is not baked: foliage,
teeth, eyes, glass. `emissive` is a light of its own: `[r, g, b]`, a single number glows white
whatever the gradient's colour. The ramp runs from the base of each element to its tip, or
with `"along": "x"|"y"|"z"` from one side of each part to the other.
`"translucency": 0..1`, also of a `cutout`, is for leaves: the share of the sun that shines
through and lights them from behind (0.4), at next to no gloss.
`"transparency": 0..1` makes it glass: it is drawn after everything solid and
darkens nothing in the baked occlusion. A closed body is enough, only the side
towards the viewer is drawn. Glass over a room needs a room: cut the body hollow
(`coupe.json`), or stand a dark or lit box behind the pane (`street/window.json`).
`"thickness"` (metres) and `"refraction"` (1.5) make it bend what is behind it, and its colour
is then that of 1 cm of glass (docs/GLASS.md).

`{ "cutout": { "parts": [...], "size": 512 }, "roughness" }` is a picture with
holes, taken of modelled parts from straight above: x -0.5..0.5 goes across it,
z 0..1 from its bottom to its top. A `scatter` with `"element": "card"` carries
it. That is how a tree gets fine needles for few triangles: model one twig with
every needle, put its picture on some thousand cards
(`examples/models/trees/spruce_a.json`). Its parts use materials of the same
table, gradient or layered, but no other cutout.
`"pictures": [{ "parts": [...] }, ...]` instead of `"parts"` puts several into one
texture; `picture` of a `scatter` picks among them. A picture may show cards with
earlier pictures of the same cutout: first a twig, then a bough made of its twigs,
for the levels further away. Lines of less than a pixel vanish: bare twigs need
about twice their real thickness.

## Variants
A recipe with `"like": "other.json"` (a file beside it) says only what is
different. Materials, parts and growths are matched by name: a material is replaced, a
part or growth takes over every key it does not say itself, new ones are added. Joints are
matched by name too, so `{ "name": "knee_l", "pos": [...] }` moves one, and
`"without": ["whistle"]` leaves parts out. A change
reaches the parts that are `like` the changed one: five spruces differ in
`trunk` and `boughs`, and snow is one more part (`examples/models/trees/`).

## Clips
`{ "name", "duration", "mirror": true, "tracks": [...] }`. A track names a
`joint` and has `keys: [[time, rx, ry, rz]]`, or `cycle: [[u, rx, ry, rz]]`
(poses at u = 0..1 of the clip, joined smoothly, the last back to the first), or `wave: { axis, degrees,
phase, bias, harmonic }` (or a list of waves), and/or `move`: `{ axis, metres,
phase }` (or a list), `{ "cycle": [[u, x, y, z]] }` or `{ "keys": [[time, x, y, z]] }`
in metres off its rest place. `keys` happen once and stay (a fall), `cycle` and
waves repeat. Tracks on `*_l` joints are mirrored to `*_r`; with
`"twin_phase": 0.5` the twin runs half a clip ahead, which makes steps of a
swing.

A whole chain moves by a curve: `{ "spline": "tail", "cycle": [[u, [x,y,z], [x,y,z], ...], ...] }`,
or `keys` with seconds. Each pose lists the same number of control points, in the metres of the
recipe with the figure at rest; the curve starts at the chain's first joint, the joints
`tail0`, `tail1`, ... lie on it, and the chain's parent carries it along. No mirrored twin.
In a running game: `kit.spline` (FIGURES.md).

## Output
Parts with layered materials share one atlas (one draw call), each gradient
material is one more. LODs are in the
same file (glTF extension `MSFT_lod`, same materials) and the engine switches
between them by itself: up to three, each ratio smaller than the one before. A
ratio alone takes over at 0.8 times itself of the view height (twice that for a
model that stands on its origin: the ball around the origin is measured); `[ratio, height]` says when.

Thinning out is good enough for a rock, not for a crown. A part with `levels` is
drawn as it is in the levels it names and left out of the others, so a tree says
itself what it is made of far away: hundreds of twigs near by, one card per bough
further off (`examples/models/trees/spruce_a.json`). Only for gradient and cutout
materials. Keep outline, covered area and colour the same from level to level and
look at both at the size where they change:
`model.render ... "away": 3, "effects": "lod_bias=2"`.

## Limits
- A joint turns and moves, it does not scale. The shapes of a face (docs/PEOPLE.md) come with people only; the face of any
  other figure is made of lids, brows, lips and a jaw on joints of their own; a pupil gets smaller by sinking it into the iris (`examples/models/park/tilly.json`).
- A card is flat: closer than about a metre the kite shows.
- No sculpting, no hand painted textures, no retopology by hand.
- Without `along` paths a texture is projected along the axes and does not follow a bent body.
- Determinism holds per build (same binary, same machine architecture).

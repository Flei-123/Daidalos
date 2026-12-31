# CAD: exact parts from sketches

Parts in **millimetres, Z up**: sketches with dimensions, made into solids, drilled,
chamfered and filleted; written as STEP (exact faces), STL and GLB, with volume,
mass, area and box. Angles are degrees. The kernel is our own (`src/cad`), lives in
the agent tool only and is not part of games.

```
build/dai cad.build  '{"part":"examples/cad/bracket.json","save":["/tmp/b.step","/tmp/b.stl"]}'
build/dai cad.build  '{"part":"examples/cad/bracket.json","set":{"width":80}}'
build/dai cad.build  '{"script":"examples/cad/flange.js","dir":"/tmp/flange"}'
build/dai cad.build  '{"script":"examples/cad/hinge.js","dir":"/tmp/hinge"}'      # three parts, one file
build/dai cad.render '{"part":"examples/cad/bracket.json","out":"/tmp/bracket.png"}'
```

## Recipe
```json
{ "name": "plate", "material": "aluminium", "params": { "w": 60, "h": "w * 2 / 3" },
  "tolerance": 0.02, "features": [ ... ] }
```
Every number may be a formula over `params` (`+ - * / ^`, `pi`, `sin cos tan asin
acos atan atan2 sqrt abs floor ceil round min max`). `set` replaces parameters:
the part is rebuilt from the recipe. `material` (steel, stainless, aluminium, brass, copper,
titanium, pla, petg, abs, pa12, ptfe, peek, quartz, glass, acrylic, rubber) or `density` (g/cm³) gives a mass. `color` `"#rrggbb"` and `opacity` (0..1) go into STEP and GLB.
`tolerance` (0.001..1 mm) is how far STL facets may lie from the true surface.

## Features, applied in order
Every feature takes `mode` (`add`, `cut`, `intersect`; holes cut, the others add),
`rotate` `[x,y,z]` and `move` `[x,y,z]`.

| type | fields |
|---|---|
| `extrude` | `sketch`; `height` (negative: the other way; `symmetric`) or `from`, `to`; `draft` angle; `chamfer` / `fillet`: `{"top": size, "bottom": size}` |
| `revolve` | `sketch` (default plane XZ); `axis`: its `"y"` (default) or `"x"`; `angle`, `from` |
| `sweep` | `sketch` (profile around [0,0], square to the path's start); `path`: `{"plane", "start", "to": [...]}` |
| `hole` | `plane`, `offset`; `at` points, `circle` `{center, r, count, angle}` or `grid` `{origin, step, count}`; `d`; `depth` or `"through"`; `counterbore` `{d, depth}`; `countersink` `{d, angle}`; `tip` (drill point of a blind hole, 118); `flip` |
| `body` | `features`: a part of its own, then combined by `mode`: the general boolean |

A hole drills from its plane **against** the normal: to drill a plate from above,
set `offset` to its thickness.

## Sketches
`plane`: `XY` (default), `XZ`, `YZ` or `{"origin", "x", "normal"}`; `offset` along
the normal. Loops inside loops become holes.

**Shapes** (`shapes`): `rect` `{at, size, centered}`, `circle` `{at, d|r}`, `ngon`
`{at, sides, across_flats|r, angle}`, `slot` `{from, to, d}`, `polygon` `{points}`,
`path` `{start, to}`. A step of `to` is a point (line) or `{"to", "center", "ccw"}`,
`{"to", "r", "ccw", "large"}` or `{"to", "tangent": true}` (arcs). `fillet` /
`chamfer` round every corner, `corners: [{"at": i, "fillet": r}]` single ones.

**Constrained drawing**: draw roughly, pin down with dimensions; a solver moves it.
```json
{ "points": { "a": [0,0], "b": [45,2], "c": [44,28], "d": [1,30], "o": [20,12] },
  "lines":  { "ab": ["a","b"], "bc": ["b","c"], "cd": ["c","d"], "da": ["d","a"] },
  "circles": { "h": { "center": "o", "r": 3 } },
  "arcs":   {},
  "constraints": [ ["fix","a",[0,0]], ["horizontal","ab"], ["vertical","bc"], ["horizontal","cd"],
                   ["vertical","da"], ["length","ab",50], ["distance","a","d",30],
                   ["radius","h",6], ["distance","o","da",15], ["distance","o","ab",15] ] }
```
Arcs are `{"center", "from", "to", "ccw"}`; names in `"construction": [...]` steer
the drawing without being part of the outline. Constraints: `fix`, `horizontal`,
`vertical`, `length`, `distance` (point-point or point-line), `dx`, `dy`, `radius`,
`diameter`, `angle`, `parallel`, `perpendicular`, `equal`, `coincident`,
`concentric`, `on`, `midpoint`, `tangent`, `symmetric`. The report's
`degrees_of_freedom` says how far the sketch could still move (0 = fully defined);
contradictions are an error naming the constraint.

## From a script
`kit.cad` builds the same recipe; `measure()` and `save()` run the kernel.
```js
var p = kit.cad.part("spacer", { material: "pla", params: { h: 8 } });
p.extrude({ height: "h", sketch: { shapes: [ kit.cad.circle(0, 0, 20), kit.cad.circle(0, 0, 8) ] } });
if (p.measure().mass_g < 3) p.save("spacer.step", { h: 12 });   // second argument: parameters for this build
```
Also `p.revolve`, `p.sweep`, `p.hole`, `p.body(other, {mode: "cut"})` and
`kit.cad.rect/circle/ngon/slot/polygon`. `save` writes below `dir` (default: the
script's folder). In a running game `kit.cad` has no kernel and says so.

## Assemblies
Parts put together, each written once however often it stands there:
```js
var hinge = kit.cad.assembly("hinge");
hinge.place(leaf, { name: "left" }).place(leaf, { name: "right", move: [40, 0, 0], rotate: [0, 0, 180] });
hinge.place(screws);                                                  // an assembly inside an assembly
var report = hinge.save(["hinge.step", "hinge.glb"], { overlaps_above: 0.5 });
```
- `rotate` turns around x, then y, then z, before `move`. A part that
  stands there twice gets a `name` for each place, the report uses it.
- STEP keeps the tree: FreeCAD, Fusion or SolidWorks show the parts by name, in their
  colours. GLB has one node for each, so a film or a game moves them one by one.
- `overlaps_above` lists pairs that share more than that many mm³ (`first`, `second`,
  `volume_mm3`). Curves are compared as facets: a pin in a bore of its own size shares a sliver.
- `measure({ overlaps_above })` gives the same report without files: mass, box, number of parts.

## What it cannot do
- Assemblies have places, no joints: a hinge opens because the script says by how much.
- Chamfer or fillet of **any edge** of a finished solid. Available: corners of a
  sketch (every side edge of an extrusion, every edge of a turned part), the top
  and bottom rim of an extrusion, countersink and counterbore of holes.
- Cap fillets need tangent joints wherever an arc is involved.
- No loft between different outlines (`draft` covers tapers), no threads, no
  shells, no STEP import.
- Parts that touch only in an edge or a point are refused: overlap them.
- Where two curved surfaces cross at an angle (a bore into a cylinder), the edge in
  STEP is a fine spline (within micrometres), as in other CAD kernels.

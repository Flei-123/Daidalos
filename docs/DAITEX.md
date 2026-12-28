# .daitex - the procedural texture baker

A `.daitex` is a small node graph, written as JSON, that bakes into the maps
this engine renders: **base colour**, **ORM**, **normal** and, when it glows,
**emissive**. It is the only way to make a procedural surface here: objects wear
the maps through a `.daimat`, models made from a recipe (`docs/MODELLING.md`)
name the same graphs in their materials.

It does not change what a material is. From `docs/MATERIALS.md`:

> **Node graphs are an authoring tool. The engine consumes maps.**

That rule is why the baker writes PNGs beside the graph and then gets out of
the way. Nothing in the renderer knows a `.daitex` exists; it draws
`beton_basecolor.png` exactly like a texture that came out of Substance.

```
projects/Untitled/assets/textures/
    beton.daitex             <- the graph, in git, 1.8 kB
    beton_basecolor.png      <- baked; sRGB
    beton_orm.png            <- baked; linear, R=AO G=roughness B=metallic
    beton_normal.png         <- baked; linear tangent space, +Y up
    lava_emissive.png        <- only for a graph with an emissive output
```

The four graphs that ship are `raufaser_wand` (woodchip wallpaper),
`pvc_boden` (sheet vinyl), `rostblech` (rusted sheet metal) and `beton`
(concrete) - the four surfaces the ground floor of INNEN is made of.

---

## From the command line

| command | what it does |
|---|---|
| `texture.templates` | the surfaces that ship with the engine |
| `texture.nodes` | every node type with its channels, parameters and ranges |
| `texture.new template=bark out=bark.daitex` | a template as a file to edit |
| `texture.bake texture=bark.daitex material=bark.daimat` | brings the maps up to date, and writes a material that wears them |
| `texture.render texture=bark.daitex out=bark.png` | a picture on a ball and a board |

`texture` is a `.daitex` path or a template's name. `texture.bake` and
`texture.render` answer with `warnings`: unknown node types, misspelled
parameters and nodes nobody reads still bake, but they are named.

Templates: `dragon_scales`, `mossy_rock`, `bark`, `needles`, `forest_soil`,
`rust`, and `grit`, a detail map. They are compiled in (`src/daitex/library/`), so a name works in every
working directory.

---

## The contract

**Deterministic.** Same graph plus same seed = bit identical PNG bytes, on
every machine, every run and **any number of cores**. There is no clock, no
`rand()` and no libm transcendental in the evaluation, the compiler may not fuse
multiplications and additions (`tools/build_texture_objs.sh`), and rows baked in
parallel never read each other: the only randomness is an integer hash
of the lattice coordinate and the seed, integer powers are repeated
multiplication, and the one place that needs `x^e` (the levels gamma) uses
`daitex::pow_pos`, written out in floats. `tests/test_daitex.cpp` bakes each
graph twice and compares the FILES byte for byte, `tests/test_daitex_surfaces.cpp`
compares 1, 3 and 16 cores and holds one digest fixed.

**Tileable.** Every generator is periodic over the unit square - the noise
lattices wrap, the blur wraps, the Sobel wraps - because the maps are
projected in world space by the triplanar material and a seam would land in
the corner of a room. The test measures the difference across the wrap against
the difference between two neighbouring columns and requires the first to be
no larger than the second.

**Baked on load and on change, never per frame.** The editor's seam
(`include/dai_daitex_host.inl`) walks the project's Assets folder twice a
second and bakes at most one graph per poll. What decides is the content, not the
clock: every baked PNG carries a stamp (a `tEXt` chunk `daitex`) with a hash of
the graph, its resolution and the baker's version, and maps whose stamps match
are left alone. A fresh checkout or a copied project bakes nothing;
`texture.bake` answers `"baked": false` then. The console line of a bake carries
the digest:

```
daitex: baked projects/Untitled/assets/textures/beton.daitex  256x256  digest 7d865afad2d81a24
```

Two machines are compared by reading that line, not by diffing a PNG.

---

## The file

```json
{
  "daitex": 1,
  "name": "Concrete",
  "resolution": 256,
  "seed": 1907,
  "tiling_m": 3.0,

  "nodes": [
    { "id": "body", "type": "noise", "kind": "perlin",
      "params": { "cells": 4, "octaves": 5, "gain": 0.5, "lacunarity": 2 } },
    { "id": "grey", "type": "colorramp", "in": "body", "stops": [
      { "t": 0.0, "rgb": [ 0.318, 0.316, 0.308 ] },
      { "t": 1.0, "rgb": [ 0.612, 0.608, 0.596 ] } ] },
    { "id": "nrm", "type": "normal", "in": "body", "params": { "strength": 2.0 } }
  ],

  "out": {
    "base_color": "grey",
    "roughness": 0.85,
    "metallic": 0.0,
    "normal": "nrm"
  }
}
```

* `resolution` is clamped to 16..2048, `seed` is what every node hashes
  against, `tiling_m` is how many metres one tile covers - the number the
  triplanar material's tiling size is set from.
* **A node may only read the nodes above it.** That is what makes the graph a
  DAG without a topological sort, and what makes the evaluation order the same
  on every machine. Inputs are `"in"`, `"in_b"` and `"fac"`.
* An `out` slot is either a node id or a plain number: metal that is metal
  everywhere does not need a node to say so. A slot nobody wrote gets the
  neutral value (white AO, 0.5 roughness, 0 metal, no glow).
* **Heights.** Name the relief in `"height"` and say in `"relief_m"` how many
  metres lie between 0 and 1. The normal map follows from that and from
  `tiling_m`, and a model baked from a recipe gets the same depth. A `normal`
  output still wins over it.
* **Channels.** Some nodes answer several questions at once: `cells` gives
  `distance`, `edge` and `id`. `"in": "stones.edge"` picks one; without a name it
  is the first. Filters hand the names on, so a warped `cells` still has an
  `edge`.

* **`"opacity"`** makes the graph a mark instead of a surface: it goes to the alpha
  of `*_basecolor.png` and says where the mark covers what it is laid on
  (docs/DECALS.md). Templates: `blood`, `rust_run`, `slime_streak`, `footprint`,
  `crack`, `grime`.

* **`"detail": true`** bakes one map, `*_detail.png`, instead of a surface: the
  close-up grain another material lays over its own maps. Red and green are the
  lean of the relief, blue is the base colour against its own average.
  `texture.bake texture=grit.daitex material=rock.daimat` adds it to the material
  that is there and sets `detail_repeat` from the two tile sizes.

### Pictures

```json
{ "id": "sign", "type": "image", "file": "signs/stop.png",
  "params": { "x": 0.25, "y": 0.2, "width": 0.5, "height": 0.5 } },
{ "id": "where", "type": "image", "kind": "alpha", "file": "signs/stop.png",
  "params": { "x": 0.25, "y": 0.2, "width": 0.5, "height": 0.5 } },
{ "id": "painted", "type": "mix", "in": "wall", "in_b": "sign", "fac": "where" }
```

PNG, JPEG or KTX2 (RGBA8, BC5, BC7), told apart by their bytes; the path is seen
from the `.daitex`. The picture is stretched over the given share of the tile and
averaged when it shrinks: `colour` as light, `data` as plain numbers - for
heights and masks. `"repeat": 4` lays the whole four times side by side: a
photographed 2 m of asphalt under the cracks and wheel tracks of an 8 m road
(`examples/graphics_target/textures/worn_road.daitex`). A missing file is an error that names it. A changed picture
bakes the maps anew.

### The nodes

`dai texture.nodes` prints every parameter with its range and meaning; the table
it reads (`src/daitex/nodes.cpp`) is also the parser's and the inspector's.

| type | kind / channels | what it is |
|---|---|---|
| `noise` | `value` `perlin` `ridged` `worley` | fractal noise; ridged has sharp crests; `cells_y` stretches it |
| `cells` | .distance .edge .id | Voronoi cells: middle, border (F2 - F1), a random grey per cell |
| `scales` | .height .edge .id | overlapping scales, tips towards the bottom of the picture (+v) |
| `scatter` | `needle` `leaf` `chip`, .height .edge .id | single pieces strewn about |
| `gradient` | `x` `y` `radial` `diag` | a ramp |
| `brick`, `checker`, `const` | | courses with mortar; 0 and 1; a number or `"rgb"` |
| `patch` | `box` `ellipse` `triangle` | one shape on an empty tile: a plate, a sole, a puddle |
| `runs` | .depth .along .id | liquid that ran down from one height |
| `text` | | words in the letters of a font file: `"text": "NO\\nENTRY", "font": "../fonts/x.otf"` |
| `image` | `colour` `data` `alpha` | a picture file, see above |
| `warp` | | moves `in` about by the grey field `in_b` |
| `mix` | `mix` `add` `sub` `mul` `min` `max` `screen` `overlay` | `in` and `in_b`, by `factor` or by the `fac` input |
| `height_blend` | .mask .height .seam | lays one height over another, filling the pits first |
| `levels`, `colorramp` | | contrast, out_min > out_max inverts; grey in, colour out |
| `blur` | | separable box, wrapped |
| `edges` | `outer` `inner` `both` | worn ridges, dirty grooves |
| `normal`, `ao` | | of a height, +Y up; ambient occlusion |

Reaches (`blur`, `edges`, `ao`) take `size`, a share of the tile, which looks the
same at every resolution, or `radius` in pixels.

A new node: its function in `src/daitex/nodes_*.cpp`, its row in `nodes.cpp`.

---

## In the editor

* **Project panel.** A `.daitex` row shows its baked base colour as the
  thumbnail, so a folder of graphs is a folder of surfaces rather than four
  identical file icons.
* **Inspector.** The preview, the names of the maps it writes, and every
  parameter of every node as an editable row - dragged like a slider, clamped
  to the range above, typed into when a number is meant exactly. `Save and
  bake` writes the file; the poll sees the newer mtime and re-bakes it, which
  is the same path a file edited outside the editor takes.
* **The panel edits the file's own text.** Each row knows the offset and the
  length of the literal it came from and writes the new number back into
  exactly that place - so formatting, key order and anything this build does
  not understand survive being edited.

## Using one in a material

The maps are ordinary files, so a `.daimat` points at them the way it points
at any other texture, and the triplanar switch is what makes them work without
a UV unwrap. The four that ship are in `projects/Untitled/assets/materials`,
one per graph:

```
daidalos-material 1
color 0.7 0.7 0.69
roughness 0.92
metallic 0
base_color_map textures/beton_basecolor.png
orm_map textures/beton_orm.png
normal_map textures/beton_normal.png
triplanar 1
triplanar_scale 3
triplanar_blend 4
```

`triplanar_scale` is the graph's own `tiling_m`: the pattern then appears at
the size it was authored at instead of at whatever the wall happens to be. The
scalars MULTIPLY their map (`docs/MATERIALS.md` again), so the numbers above
tint what the ORM already carries rather than replacing it.

## Where it lives

| file | what it is |
|---|---|
| `src/daitex/` | the baker; its README names the files |
| `include/dai_daitex.h` | one header for all of it |
| `include/dai_daitex_host.inl` | the editor/tool seam: watch, bake, preview |
| `src/dai_editor_ui_daitex.inl` | the inspector |
| `src/agent/commands/cmd_texture.cpp` | the `texture.*` commands |
| `src/modelling/texture.cpp` | the same surfaces on recipe models |
| `tests/test_daitex.cpp`, `tests/test_daitex_surfaces.cpp` | format, old nodes, determinism; new nodes, templates, core counts |

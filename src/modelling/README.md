# modelling

A model is a JSON recipe; this folder turns it into a skinned, textured glTF.
No renderer, no editor: it builds into `build/libdaidalos_model.a` on its own.

Entry points: `include/dai_modelling.h` (C API), `asset.hpp` (C++ pipeline).
Recipe format: `docs/MODELLING.md`. Examples: `examples/models/`.
Tests: `tests/test_modelling.cpp`. Agent commands:
`src/agent/commands/cmd_model.cpp`, pictures: `src/agent/model_stage.cpp`.

Pipeline: `recipe.cpp` -> `part.cpp` (shapes, placement, budgets) ->
`assemble.cpp` (skin, unwrap, bake, LODs) -> `export.cpp`.

| File | Job |
|---|---|
| `mesh`, `noise`, `bvh`, `path`, `skeleton` | shared building blocks |
| `shapes.cpp` | shape registry: a new shape is a builder plus one line here |
| `shape_blockout.cpp` | the editor's blockout primitives, CSG and modifiers |
| `shape_field.cpp`, `sdf`, `polygonise.cpp` | blended bodies |
| `displace` | noise displacement (field or vertices) |
| `shape_sweep.cpp` | loft and lathe |
| `shape_membrane.cpp`, `shape_scatter.cpp` | wings; needles, spikes, teeth |
| `texture` | a `.daitex` surface projected onto the body; the only source of patterns |
| `material`, `bake`, `unwrap` | layers and masks, normal/AO baking, UV atlas |
| `skin`, `clips` | weights and animation |
| `simplify`, `check` | triangle budgets, mesh report |
| `thin_out` | coarser levels of foliage: fewer, larger pieces |

Rule: the same recipe gives the same bytes. No clock, no unseeded random, no
iteration over hashed containers where the order reaches the output, and any
thread only writes its own texels.

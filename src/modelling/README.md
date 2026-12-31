# modelling

A model is a JSON recipe; this folder turns it into a skinned, textured glTF.
No renderer, no editor: it builds into `build/libdaidalos_model.a` on its own.

Entry points: `include/dai_modelling.h` (C API), `asset.hpp` (C++ pipeline).
Recipe format: `docs/MODELLING.md`. Examples: `examples/models/`.
Tests: `tests/test_modelling.cpp`, `tests/test_modelling_forms.cpp`, `tests/test_modelling_foliage.cpp`, `tests/test_modelling_growth.cpp`, `tests/test_modelling_soft.cpp`, `tests/test_modelling_weather.cpp`,
`tests/test_modelling_motion.cpp`. Agent commands:
`src/agent/commands/cmd_model.cpp`, pictures: `src/agent/model_stage.cpp`.

Pipeline: `recipe.cpp` -> `part.cpp` (shapes, placement, budgets) ->
`assemble.cpp` (skin, unwrap, bake, LODs) -> `export.cpp`.

| File | Job |
|---|---|
| `mesh`, `curve`, `noise`, `bvh`, `path`, `skeleton` | shared building blocks |
| `coplanar` | faces sharing a plane: settled at model.build, reported by scene.check |
| `layers` | thin layers that something comes through (model.build and scene.check) |
| `shapes.cpp` | shape registry: a new shape is a builder plus one line here |
| `shape_blockout.cpp` | the editor's blockout primitives, CSG and modifiers |
| `shape_field.cpp`, `sdf`, `hull`, `polygonise.cpp` | blended bodies, bodies from cross sections |
| `displace` | noise displacement (field or vertices) |
| `shape_sweep.cpp`, `sweep.hpp` | loft and lathe |
| `shape_cloth.cpp`, `cloth` | cushions and draped cloth, by simulation |
| `growth`, `shape_branches.cpp` | branches that grow into a crown; their wood and what lies on it. `scatter` sets leaves on the same growth |
| `shape_membrane.cpp`, `shape_scatter.cpp` | wings; needles, spikes, teeth, leaves, cards |
| `shape_fur.cpp` | tufts out of the skin of other parts; `scatter_element` is the needle, leaf or card it shares with `scatter` |
| `shape_plate.cpp` | a flat outline with depth and a rounded rim |
| `shape_text.cpp` | words as solid letters from a font file |
| `flat.hpp` | outlines with holes to a body with depth, for both |
| `recipe_like` | recipes and parts that say only what is different |
| `texture` | a `.daitex` surface projected onto the body; the only source of patterns |
| `material`, `mask`, `flow` | layers, where they belong, patterns that follow a bent body |
| `form`, `runs` | what the shape does to the surface: joints, edges, trails of water; read by masks (`worn`) |
| `weathering`, `weathering/*.inc` | ready made layers of rust, wet and oil |
| `ramp`, `cutout` | the two unbaked materials: colour ramps, pictures with holes |
| `bake`, `unwrap` | normal/AO baking, UV atlas |
| `skin`, `clips`, `spline_clip` | weights and animation; a chain moved by a curve |
| `simplify`, `check` | triangle budgets, mesh report |
| `levels` | the coarser version of any surface; imported models use it too |
| `thin_out` | coarser levels of foliage: fewer, larger pieces |

Rule: the same recipe gives the same bytes. No clock, no unseeded random, no
iteration over hashed containers where the order reaches the output, and any
thread only writes its own texels.

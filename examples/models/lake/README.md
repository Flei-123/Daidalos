# examples/models/lake

What stands and floats at a mountain lake in winter. Metres. Checked by
`tests/test_modelling_forms.cpp`.

| recipe | what and where its origin is | triangles |
|---|---|---|
| `glass_x` | the X, 66 m high, four blocks of glass, each around a glowing core. Faces +z; origin under its middle, its foot 1.5 m below the ground | 7888 |
| `rowing_boat` | 4.6 m, bow to +z, with a rower and a lantern at the bow; origin at the waterline, amidships | 11888 / 5350 / 2598 |
| `shore_rock_a`, `_b`, `_c` | a boulder, a flat slab, an upright one; wet foot, snow on top. `_b` and `_c` are `like` `_a` | 2600 / 1040 / 390 |

Materials of `glass_x`: `glass_light`, `glass_dark`, `glass_teal_top`,
`glass_teal_bottom` and `core_` with the same endings; the seam between two
blocks is 0.22 m wide. A node with `glow.enabled` lights it (docs/LIGHTING.md). The lantern's flame is `lantern_glow`; it has no light of
its own, put a point light at (0, 0.9, 1.6).

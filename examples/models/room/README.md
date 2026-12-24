# examples/models/room

What furnishes a living room, for any scene. Built by `model.build`, placed by
`examples/graphics_target/interior.py`. Metres; the origin is on the floor or at
the point the thing hangs from. Checked by `tests/test_modelling_forms.cpp`.

| recipe | origin |
|---|---|
| `sofa`, `rug`, `coffee_table`, `sideboard`, `bookshelf`, `table_lamp`, `floor_lamp`, `houseplant` | middle of its foot, front towards +z |
| `books` | one row of 0.69 m for a shelf board; several rows stay one draw call |
| `radiator`, `panel_door`, `prints` | on the wall it stands or hangs at, facing +z |
| `curtain` | the rod; one half of a pair, hangs down 2.35 m |

Cushions, blanket and curtain are simulated cloth (`docs/MODELLING.md`), the
fabrics are `textures/boucle`, `linen` and `knit`.

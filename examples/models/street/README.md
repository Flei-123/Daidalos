# examples/models/street

Parts of a house front and what stands on a pavement. Built by `model.build`,
put together by `examples/graphics_target/houses.py` and `street.py`. Metres,
facing +z. Checked by `tests/test_modelling_forms.cpp`.

| recipe | what and where its origin is |
|---|---|
| `window` | frame, casements, curtains and stone surround for an opening of 1.05 x 1.5 m; origin in the middle of the opening, on the wall's face. Stand a dark or lit box 0.92 m behind it: that is the room |
| `cornice` | 2.2 m, repeat it; origin on the top edge of the wall. Half as large it is the band above a ground floor |
| `quoins` | 3 m of dressed corner; origin on the corner, blocks run to -x and -z |
| `shopfront` | for an opening of 3.6 x 2.3 m, with sign and glass; origin at the pavement, on the wall's face |
| `shop_door` | for an opening of 1.1 x 2.3 m, same origin |
| `pottery_display`, `pottery_row` | a window display of 3.3 m, a shelf's worth of 1.4 m |
| `downpipe` | 9 m with its swan neck |
| `street_lamp`, `direction_sign`, `litter_bin`, `bollard`, `planter`, `tree` | middle of the foot |
| `drain_covers`, `gully`, `leaf_litter` | lie on the road, a few millimetres high |

Copies share one draw call per material when the scene gives them
`renderer.bake 2` (light probes instead of a light map each).

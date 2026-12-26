# examples/models/park_kit

The parts of an old amusement park in the Alps, 1970s, in the snow: house fronts, signs,
fences, lamps, what lies about. Metres; origin at the foot, on the wall or on the wire,
front to +z. Every recipe is `like` `plank.json`, which holds the paints, woods and metals.
`examples/whistle_peak` puts them together (`dressing.py`, `dress_*.py`).

| parts | how they go together |
|---|---|
| `shopfront_*` + `upper_*` | a ground floor of 9.8 x 3.3 m and what stands on it at y = 3.3; `shopfront_open` has a doorway |
| `sign_*` | boards of 4.8 x 0.78 m. A new one: `like` `sign_souvenirs`, other words, other paint |
| `display_*` | goods for a window of 3.4 x 1.75 m, with bench, shelves and back |
| `poster_*` | 0.7 x 1 m of paper, for walls or `poster_board` |
| `gate_tower`, `gate_sign`, `park_gate`, `palisade_*`, `ticket_booth`, `street_gate` | the entrance |
| `garland_*`, `cables`, `bunting`, `icicles_*` | hang from y = 0; `garland_street` is 12 m wide |
| `snow_bank`, `snow_drift` | cover seams on the ground |
| the rest | lamp post, television, bench, cart, sledge, the things to pick up |

- The glass of a lamp is its own part (`garland_street.glb#bulb`): a node with only that
  part and the material `bulb.daimat` shines, with `bulb_off.daimat` it does not.
- `textures/`: boards, paint, plaster, tin, and the snowy grounds.
- Signs have no `lods`: thinning out drops whole letters.
- Fonts: `../fonts`. All words and pictures are made up for this park.
- Checked with every other recipe by `tests/test_modelling_forms.cpp`.

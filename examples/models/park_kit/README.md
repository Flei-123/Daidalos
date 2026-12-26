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
| `snow_bank`, `snow_drift` | cover seams on the ground; the ragged foot of `snow_drift` points to +z, over the edge of a way (`way_edges` in `dressing.py`) |
| `panes_*` | the glass of a window of `shopfront_*`: whole, one broken, boarded up |
| `carousel_*` | base, roof, bulbs and three horses; the ring turns, the base stays |
| `theatre_front`, `theatre_wing`, `theatre_wing_b` (other snow foot), `theatre_door`, `theatre_bulbs` | the front, 0.15 m before the wall |
| `theatre_seats`, `stage_*`, `proscenium`, `wainscot`, `chandelier`, `costume_rack` ... | rooms; `wainscot` is 1.5 m wide |
| `kiosk_*`, `fair_organ`, `iron_railing` | the square |
| `jetty_*`, `boat_shed`, `pump_house`, `row_boat*`, `swan_boat`, `ice_floes` | the lake; the water lies at y = -0.85 of the shore |
| `coaster_car`, `coaster_station`, `tunnel_mouth` | the coaster; its timber is made by `examples/whistle_peak/coaster.py` |
| `pipe_run`, `cage_lamp`, `bulkhead`, `station_*`, `mixing_desk`, `screen_rack` | tunnel, station, broadcast room; `pipe_run` is 4 m long and joins its own ends |
| `*_dry` | the same thing without snow, for rooms |
| the rest | lamp post, television, bench, cart, sledge, the things to pick up |

- The glass of a lamp is its own part (`garland_street.glb#bulb`): a node with only that
  part and the material `bulb.daimat` shines, with `bulb_off.daimat` it does not. Lamps
  nobody switches have a material of that name in the recipe (`chandelier`).
- Snow on things is a part with the material `snow.daimat`: it wears the snow of the ground.
  What was shovelled or blown against a wall wears `snow_broken.daimat`: crumbs and slabs.
- Old paint comes off in `pieces` (docs/MODELLING.md) of `textures/flakes.daitex`.
- `textures/`: boards, paint, plaster, tin, wallpaper, carpet, concrete, and the snowy grounds.
- Signs have no `lods`: thinning out drops whole letters.
- Fonts: `../fonts`. All words and pictures are made up for this park.
- Checked with every other recipe by `tests/test_modelling_forms.cpp`.

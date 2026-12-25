# examples/models/trees

The trees of a mountain forest: five spruces, each bare (`spruce_a`) and with snow
(`spruce_a_snow`), a larch, a beech and a bush. Metres, origin at the foot of the trunk. Checked by
`tests/test_modelling_forms.cpp`; the building blocks by
`tests/test_modelling_foliage.cpp`.

| recipe | height | what it is | triangles bare | with snow |
|---|---|---|---|---|
| `spruce_a` | 18 m | the usual one; the others are `like` it | 14584 / 5090 / 1470 / 312 | 20648 / 7214 / 2078 / 432 |
| `spruce_b` | 19 m | slim | 15994 / 5602 / 1610 / 362 | 22658 / 7934 / 2278 / 494 |
| `spruce_c` | 24 m | old and broad, bare foot | 18344 / 6408 / 1836 / 400 | 26008 / 9088 / 2600 / 552 |
| `spruce_d` | 7 m | young, boughs down to the ground | 8474 / 2964 / 802 / 158 | 11938 / 4176 / 1150 / 238 |
| `spruce_e` | 18 m | crooked, with gaps | 9884 / 3456 / 956 / 186 | 13948 / 4880 / 1364 / 266 |
| `larch` | 22 m | light green, sees through | 10354 / 3632 / 1038 / 262 | |
| `beech` | 18 m | round crown of cards | 8948 / 3128 / 848 / 152 | |
| `bush` | 3.5 m | undergrowth of a shore | 3356 / 1172 / 304 / 60 | |

The levels of detail take over at 28, 8 and 1.6 percent of the picture's height.

One twig is modelled with every needle and photographed (`twig`, a `cutout`
material); boughs carry it on cards. Snow is a second picture (`snow_twig`) on
the same cards, a hand's breadth higher, so the trees stay dark from below. For
another tree write a recipe `like` `spruce_a.json` with its own `trunk` and
`boughs`.

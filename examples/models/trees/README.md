# examples/models/trees

The plants of a mountain forest and its shore, each for summer (`beech_a`) and with
snow (`beech_a_snow`), and its dead wood. Metres, origin at the foot. Checked by
`tests/test_modelling_forms.cpp` (closed meshes) and `tests/test_modelling_growth.cpp`
(under 1000 triangles far away); the building blocks by the latter and
`tests/test_modelling_foliage.cpp`.

| recipe | height | what it is | triangles per level | with snow |
|---|---|---|---|---|
| `spruce_a` | 18 m | the usual one; the other conifers are `like` it | 14584 / 1949 / 679 / 271 | 20648 / 2613 / 1295 / 527 |
| `spruce_b` | 19 m | slim | 15994 / 2129 / 719 / 297 | 22658 / 2853 / 1395 / 577 |
| `spruce_c` | 24 m | old and broad, bare foot | 18344 / 2429 / 819 / 341 | 26008 / 3253 / 1595 / 661 |
| `spruce_d` | 7 m | young, boughs down to the ground | 8474 / 1169 / 417 / 167 | 11938 / 1573 / 773 / 319 |
| `spruce_e` | 18 m | crooked, with gaps | 9884 / 1349 / 473 / 197 | 13948 / 1813 / 889 / 373 |
| `larch` | 21 m | light green, sees through | 10348 / 1407 / 477 / 213 |  |
| `beech_a` | 17 m | grown in the open; the other broad-leaved ones are `like` it | 13494 / 4488 / 1167 / 405 | 15810 / 8484 / 2128 / 542 |
| `beech_b` | 21 m | from a closed wood: slim, bare trunk, high crown | 12942 / 3996 / 1105 / 427 | 14780 / 7514 / 2066 / 564 |
| `beech_c` | 14 m | low fork, broad crown, yellowish green | 13478 / 4494 / 1141 / 399 | 15850 / 8546 / 2102 / 536 |
| `birch_a` | 16 m | white bark, hanging twigs | 9414 / 2464 / 871 / 335 | 10264 / 4674 / 1312 / 440 |
| `birch_b` | 13 m | two trunks | 9336 / 2438 / 819 / 317 | 10284 / 4746 / 1260 / 422 |
| `bush_a` | 4 m | a hazel: many upright stems | 5870 / 2066 / 683 / 229 | 6684 / 3640 / 924 / 294 |
| `bush_b` | 3 m | low and broad | 5306 / 1648 / 537 / 181 | 5926 / 3028 / 778 / 246 |
| `dead_tree` | 8 m | broken off, some dead limbs left | 1870 / 740 / 306 | 2440 / 870 / 346 |
| `fallen_tree` | 14 m long | with its root plate | 5308 / 1864 / 526 | 7622 / 2674 / 716 |
| `stump` | 0.5 m | sawn off, mossy roots | 1576 / 550 / 184 | 1760 / 614 / 202 |
| `reed` | 2.5 m | a clump of 2 m with plumes, for shallow shores | 104 / 36 / 12 | 244 / 78 / 26 |
| `tall_grass` | 1.3 m | a clump of 1.5 m, some of it dry | 104 / 32 / 12 | 244 / 74 / 30 |

A level takes over by the ball around the origin, which is twice as high as a
standing tree: `[0.2, 0.6]` in `lods` means a tree of 30 percent of the picture's height.
Copies of a `scatter` node end as flat pictures at about 6 percent (docs/LAND.md),
so there the coarsest level is hardly seen.

**Conifers.** One twig is modelled with every needle and photographed (`twig`,
picture 0), a bough made of ten twigs is picture 1. Near by a bough is modelled wood
with 17 cards of twigs, further off three cards, then one, then one for every
two and a half boughs. Snow is a second cutout (`snow_twig`) on the same cards, a hand's
breadth higher, so the trees stay dark from below. For another tree write a
recipe `like` `spruce_a.json` with its own `trunk` and `boughs`.

**Broad-leaved trees and bushes.** Given are the stems and some balls that make up
the crown; the branches between them grow (`growths`, docs/MODELLING.md) and carry
cards of leaves. For another one write a recipe `like` `beech_a.json` with its own
growth and leaf colours. In winter the same cards carry bare twigs with hoarfrost,
and `load` puts snow on every branch that is level enough. The winter of a variant is
`like` the winter of the first one, on the wood of its own summer (`beech_b_snow.json`).

**Reeds and grass** are upright cards that face all ways. The mound of snow at their
feet is meant for snowy ground.

Bare trees still cast the shadow of whole cards, as if they had leaves: the shadow
map does not see the holes of a cutout.

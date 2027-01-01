# human

The key `human` of a model recipe: a few sliders become a dressed person with bones,
eyes, teeth, hair and a face that moves. For users: `docs/PEOPLE.md`.

Entry point: `figure.hpp` (`make_figure`, `join`), called by `src/modelling/recipe.cpp`.
`human.options` (`src/agent/commands/cmd_human.cpp`) reads `sliders` and `catalogue`.
Tests: `tests/test_human.cpp` (without downloads), `tests/test_clothes.cpp` (the examples in
motion: no layer comes out of the one over it), `tests/agent_people.py`.

| File | Job |
|---|---|
| `archive`, `library` | the published CC0 zips: download, cache, one file out of one |
| `credits` | their entry in the project's `assets/library/licences.json` |
| `pack`, `pack_build` | body, shapes and weights of all zips in one file that loads fast |
| `slider_table.cpp`, `sliders` | names, ranges and shapes of every slider; `seed` |
| `body`, `rig` | the shaped body; its bones under the engine's joint names, relaxed fingers |
| `catalogue`, `catalogue_*.inc` | hair, clothes, skins, eyes: a new one is one line |
| `describe`, `describe_words.inc` | one sentence as keys of `human`: a new word is one line |
| `outfit` | what the recipe chose of them |
| `garment`, `sheet` | a published garment, fitted to the body at hand |
| `headwear`, `skull`, `knit` | caps and helmets made to the head at hand, and their wool |
| `under_hat` | whatever covers the head displaces hair and beard: one rule for all of it |
| `wearing` | clothes over clothes: the softer one gives way and moves along |
| `layers` | skin under clothes; nothing hidden is drawn |
| `backs` | inner sides of cloth and strands |
| `complexion` | blood and shade in the colour of a face |
| `posture` | the clip "stand" of a recipe without one: weight on one leg, by seed |
| `painting`, `fringe` | skin tones, palms, shade in the mouth, dyed cloth and hair, frayed beards |
| `raster` | the pixels of a picture that a mesh wears |
| `swing` | joint chains for long hair and hems, so that they swing |
| `figure` | puts it all together |

Only data is used, never code, of MakeHuman and its add-ons. The archives hold CC0
files; an item whose own header says otherwise stays out of the catalogue.

The same recipe gives the same bytes: threads write only their own points.

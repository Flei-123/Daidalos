# examples/models

Models written as recipes (`docs/MODELLING.md`): no Blender, no model files in
git. `build/dai model.build recipe=examples/models/coupe.json out=coupe.glb`
builds one, `model.render` shows it.

| recipe | what it is | shows |
|---|---|---|
| `armchair.json` | leather club chair, wooden legs | rounded boxes, closed lofts as piping, seams, copies |
| `coupe.json` | a fastback of our own design | `hull` bodies, a hollow cabin behind glass, trim and panel gaps laid on the body |
| `dragon.json` | winged, four legs; clips `flap`, `glide` | skeleton, muscles, scales along paths, wing skin on its arm |
| `explorer.json` | figure in a work suit; clips `walk`, `idle` | the same blocks on two legs, `cycle` and `twin_phase` |
| `mossy_rock.json` | a boulder | displacement, moss by slope |

`textures/` holds the `.daitex` surfaces they share. `tests/test_modelling_forms.cpp`
builds every recipe here and in the folders below, and refuses open or flipped
meshes: a new recipe is covered as soon as it lies there.

- `trees/`: spruces, a larch, beeches, birches, bushes, dead wood, reeds and high grass, for summer and with snow.
- `lake/`: what stands and floats at the lake: the glass X, a rowing boat, shore rocks.
- `park/`: the mascot of the amusement park and a tall variant of it, both with a face and clips.
- `park_kit/`: house fronts, signs, lamps and small things of that park, a kit to build streets from.
- `fonts/`: letters for signs.
- `room/`: what furnishes a living room.
- `street/`: the parts of a house front and what stands on a pavement.

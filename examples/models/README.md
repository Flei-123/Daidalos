# examples/models

Models written as recipes (`docs/MODELLING.md`): no Blender, no model files in
git. `build/dai model.build recipe=examples/models/coupe.json out=coupe.glb`
builds one, `model.render` shows it.

| recipe | what it is | shows |
|---|---|---|
| `armchair.json` | leather club chair, wooden legs | rounded boxes, closed lofts as piping, seams, copies |
| `coupe.json` | a fastback of our own design | `hull` bodies, windows cut out, trim laid on the body, panel gaps |
| `dragon.json` | winged, four legs; clips `flap`, `glide` | skeleton, muscles, scales along paths, wing skin on its arm |
| `explorer.json` | figure in a work suit; clips `walk`, `idle` | the same blocks on two legs, `cycle` and `twin_phase` |
| `conifer.json` | a spruce | `spiral`, `like`, scattered needles |
| `mossy_rock.json` | a boulder | displacement, moss by slope |

`textures/` holds the `.daitex` surfaces they share. `tests/test_modelling_forms.cpp`
builds every recipe here and refuses open or flipped meshes, so a new recipe is
covered as soon as it lies in this folder.

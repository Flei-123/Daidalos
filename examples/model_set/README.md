# examples/model_set

Finished CC0 models from Poly Haven, as a list: the files are not in git, each
entry in `licences.json` names its author and page. Into a project, like
`examples/photo_set`:

```
mkdir -p MyGame/assets/library
cp examples/model_set/licences.json MyGame/assets/library/
build/dai asset.restore project=MyGame
```

One more: `build/dai asset.import source=polyhaven id=ArmChair_01 project=MyGame`
(`resolution=1|2|4`, `triangles=40000`; `docs/ASSET_LIBRARY.md`).

| id | what | triangles, finest to coarsest |
|---|---|---|
| `ArmChair_01` | upholstered chair, 1.07 m high | 5626 / 1968 / 552 |
| `namaqualand_boulder_02` | boulder, 2.5 m wide | 39990 / 13997 / 3993 / 989 |
| `potted_plant_01` | house plant in a pot, 1.3 m | 41228 / 14057 / 5074 / 988 |
| `quiver_tree_02` | small quiver tree, 1.5 m | 39995 / 13990 / 3988 / 951 |
| `fern_02` | four ferns, a file each | 4768 to 1568 in the finest |
| `fir_sapling` | three young firs, a file each | about 40000 in the finest |
| `shrub_sorrel_01` | eleven small shrubs, a file each | 126 to 1980 in the finest |

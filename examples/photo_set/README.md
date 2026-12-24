# examples/photo_set

Photographed surfaces and skies for a street corner and a furnished room, as a
list: the pictures are not in git. All of them are CC0 1.0, each entry in
`licences.json` names its author and page. Into a project:

```
mkdir -p MyGame/assets/library
cp examples/photo_set/licences.json MyGame/assets/library/
build/dai asset.restore project=MyGame
```

downloads what is missing (about 100 MB, needs the net).

| id | for |
|---|---|
| `polyhaven/clean_asphalt` | road surface |
| `polyhaven/asphalt_02` | older road with long cracks |
| `polyhaven/painted_plaster_wall` | house fronts, room walls |
| `polyhaven/concrete_pavement_02` | pavement slabs, 30 cm |
| `polyhaven/red_brick_03` | brick house fronts |
| `polyhaven/wood_floor`, `polyhaven/herringbone_parquet` | floors |
| `ambientcg/Wallpaper001A`, `ambientcg/Wallpaper001C` | wallpaper, clean and stained; nearly white, tint it in the `.daimat` |
| `polyhaven/wide_street_01` | street by day, with a sun |
| `polyhaven/potsdamer_platz` | street at night, no sun |

ambientCG does not say how large its wallpapers are; `tile_m` 2 is a guess.

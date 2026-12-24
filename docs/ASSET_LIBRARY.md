# Free surfaces and skies

Photographed materials and HDR skies from the net, for commands and agents:

```
build/dai asset.sources
build/dai asset.search  source=polyhaven words="worn asphalt"
build/dai asset.import  source=polyhaven id=asphalt_01 project=MyGame
build/dai asset.search  source=polyhaven kind=sky words="night street"
build/dai asset.import  source=polyhaven id=potsdamer_platz project=MyGame
build/dai asset.licences project=MyGame
build/dai asset.restore  project=MyGame
```

## Sources

| source | what | licence, as stated on its own page |
|---|---|---|
| `polyhaven` (Poly Haven) | surfaces, skies | CC0 1.0, https://polyhaven.com/license |
| `ambientcg` (ambientCG) | surfaces | CC0 1.0, https://docs.ambientcg.com/license/ |

CC0: free for any use, also commercial, credit not required. Poly Haven asks
programs that use its API to name themselves and to show users where the assets
come from; the engine does the first, answers and the licence list the second.

ambientCG's skies are OpenEXR, which the engine does not read.

## What lands in the project

`assets/library/<source>/<id>/`, a folder of its own per asset:

| file | |
|---|---|
| `color`, `normal`, `height` | the pictures as downloaded |
| `orm` | occlusion, roughness, metallic in one map; packed here when the source has them apart |
| `<id>.daimat` | the material, projected in the world at its real size (`docs/MATERIALS.md`) |
| `<id>.daitex` | only with `graph=true`: the same surface for model recipes (`"texture": ".../<id>.daitex"`, `docs/MODELLING.md`) and other graphs |
| `<id>.hdr` | a sky |

`tile_m` is what the source says one repeat covers. Where it says nothing the
answer warns, and the caller should pass one. How deep a height map is nobody
says; it is measured against the normal map (`relief_m`).

**Skies.** The answer's `light` has what the picture measures: `sun_direction`
(towards the sun) and `sun_color`, missing when no single source stands out, and
the mean light from above and below (`sky_color`, `ground_color`). All linear, in
the picture's own units. Reading and measuring: `src/dai_hdr.hpp`; `sky_direction()`
there says which way a pixel looks.

## Licences

`assets/library/licences.json` lists every asset with its author, licence and
page. It lies in `assets/`, so an exported game carries it. `asset.licences` also
names files that are missing and folders nobody has a licence for.

**Keep the pictures out of git:** ignore `assets/library/*/` and commit
`licences.json`. `asset.restore` downloads what the list names and the disk
lacks.

## Downloads are not trusted

Links must point back at the source. An archive is read in memory: names in it
choose no path, everything the engine has no use for is dropped. Every picture is
decoded before anything is written, and a folder without a licence entry is never
touched.

Code: `src/assetlib/README.md`.

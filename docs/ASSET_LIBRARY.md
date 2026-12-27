# Free surfaces, skies, models and sounds

Photographed materials, HDR skies, finished models and recorded sounds from the net, for commands and agents:

```
build/dai asset.sources
build/dai asset.search  source=polyhaven words="worn asphalt"
build/dai asset.import  source=polyhaven id=asphalt_01 project=MyGame
build/dai asset.search  source=polyhaven kind=sky words="night street"
build/dai asset.import  source=polyhaven id=potsdamer_platz project=MyGame
build/dai asset.search  source=polyhaven kind=model words="armchair"
build/dai asset.import  source=polyhaven id=ArmChair_01 resolution=2 project=MyGame
build/dai asset.search  source=fsd50k words="chain ratchet"
build/dai asset.import  source=fsd50k id=171510 project=MyGame
build/dai asset.licences project=MyGame
build/dai asset.restore  project=MyGame
```

## Sources

| source | what | licence, as stated on its own page |
|---|---|---|
| `polyhaven` (Poly Haven) | surfaces, skies, models | CC0 1.0, https://polyhaven.com/license |
| `ambientcg` (ambientCG) | surfaces | CC0 1.0, https://docs.ambientcg.com/license/ |
| `fsd50k` (FSD50K, clips from Freesound) | sounds | CC0 clips only, per clip, https://zenodo.org/records/4060432 |

CC0: free for any use, also commercial, credit not required. Poly Haven asks
programs that use its API to name themselves and to show users where the assets
come from; the engine does the first, answers and the licence list the second.

ambientCG's skies are OpenEXR, which the engine does not read.

FSD50K's 51,000 clips carry the licence their uploader chose; the others are never
offered. Index and clips are fetched from a copy pinned to one commit and kept in the
user cache (`~/.cache/daidalos/library`), so they are downloaded once.

## What lands in the project

`assets/library/<source>/<id>/`, a folder of its own per asset:

| file | |
|---|---|
| `color`, `normal`, `height` | the pictures as downloaded |
| `orm` | occlusion, roughness, metallic in one map; packed here when the source has them apart |
| `<id>.daimat` | the material, projected in the world at its real size (`docs/MATERIALS.md`) |
| `<id>.daitex` | only with `graph=true`: the same surface for model recipes (`"texture": ".../<id>.daitex"`, `docs/MODELLING.md`) and other graphs |
| `<id>.hdr` | a sky |
| `<id>.wav` | a sound, for a `sample` layer of `sound.build` (`docs/SOUND.md`) |
| `<id>.glb` | a model with its pictures and levels of detail; a collection gives `<id>_a.glb`, `<id>_b.glb`, ... |

`tile_m` is what the source says one repeat covers. Where it says nothing the
answer warns, and the caller should pass one. How deep a height map is nobody
says; it is measured against the normal map (`relief_m`).

**Skies.** The answer's `light` has what the picture measures: `sun_direction`
(towards the sun) and `sun_color`, missing when no single source stands out, and
the mean light from above and below (`sky_color`, `ground_color`). All linear, in
the picture's own units. Reading and measuring: `src/dai_hdr.hpp`; `sky_direction()`
there says which way a pixel looks.

**Models.** Metres and glTF normal maps, as the source delivers them. The answer
lists every piece with its size (`size_m`) and the triangles per level.

- `resolution`: thousands of pixels per picture, 1 is enough for most props.
- `triangles`: the most a piece may have, 40000 unless told otherwise. Scans and
  trees have up to millions; reduced more than twenty times a tree gets gaps, the
  answer warns then. Take a smaller plant or a higher number.
- Coarser levels (35 %, 10 %, 2.5 %) lie inside the `.glb`; levels below 300
  triangles are left out.
- Leaves: the opacity picture goes into the alpha of the colour, the material is
  cut out (`alphaMode: MASK`) and every leaf gets a back, because the engine draws
  front faces only. `triangles` counts both sides.
- Pieces of a collection (`fern_02_a`, `fern_02_b`) become files of their own,
  moved to the origin. Parts of one thing (pot, soil, leaves) stay together.
- Bones and clips are left out, with a warning.

Look at one with `model.render`; `away=8` steps back so that the levels show.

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

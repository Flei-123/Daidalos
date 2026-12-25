# examples/valley

A real landscape as one scene: the Vorderer Gosausee, the Dachstein 10 km behind
it, 85 000 trees where the laser scan has seen one: spruces on the slopes, larches
higher up, beeches and bushes near the shore. A day in summer, snow only on the
summits. Built with the commands an agent has, filmed with one film file
(docs/LAND.md, docs/FILM.md).

**Terrain and trees: BEV (Bundesamt für Eich- und Vermessungswesen), Airborne
Laserscanning, 1 m, CC BY 4.0, https://data.bev.gv.at** - whoever shows a picture
of this valley has to say so; `valley.film` does it in its last seconds.

    python3 examples/valley/build.py DEM
    build/dai film.sheet project=examples/valley/project film=valley.film out=sheet.png
    build/dai film.render project=examples/valley/project film=valley.film out=valley.mp4

- `DEM` is a folder with three north-up windows of the scan as numpy arrays, all
  with the north west corner E 4584200 N 2719800 (EPSG:3035):
  `ground_far.npy` (terrain, 2 m, 7850 x 7900), `ground_near.npy` and
  `surface_near.npy` (terrain and surface, 1 m, 6800 x 6600). They are cut out of
  `ALS_DTM` / `ALS_DSM_CRS3035RES50000mN2700000E4550000.tif` of 15.09.2024.
- `convert.py` makes the heightmap and the list of trees out of them,
  `build.py` (with `tools/project_builder.py`) the project, `valley.film` is the flight.
- `licences.json` names the photographed ground (Poly Haven, all CC0); `build.py`
  fetches it with `asset.restore`.
- `project/` is generated (about 95 MB) and not in git.
- The bed of the lake is made up: the scan ends at the surface.
- Needs numpy and scipy, only for the conversion.

Measured on an RTX 3060 at 1920x1080 (`dai perf`, 300 ticks, `quality=high`): over
the lake 17.6 ms GPU, from 60 m above it 16.8 ms; `quality=medium` over the lake
11.4 ms. 400 MB of memory, 190 MB of textures; the first picture takes 5.4 s, most
of it for drawing the far cards of the eight plants. The film: 0.86 s per picture of
eight samples.

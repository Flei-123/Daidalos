# examples/valley

A real landscape as one scene: the Vorderer Gosausee, the Dachstein 10 km behind
it, 95 000 trees where the laser scan has seen one. Built with the commands an
agent has, filmed with one film file (docs/LAND.md, docs/FILM.md).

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
  `build.py` the project, `valley.film` is the flight.
- `project/` is generated (about 60 MB) and not in git.
- The bed of the lake is made up: the scan ends at the surface.
- Needs numpy and scipy, only for the conversion.

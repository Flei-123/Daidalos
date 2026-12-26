# examples/lake

Dawn over the Vorderer Gosausee with a glass mark that glows, as in the XoffiOS
film: painted sky, mist, snowy rock, 25 000 snow covered spruces, edge-lit glass.
Built with the commands an agent has, filmed with one film file (docs/LAND.md,
docs/LIGHTING.md, docs/FILM.md).

**Terrain and trees: BEV (Bundesamt für Eich- und Vermessungswesen), Airborne
Laserscanning, 1 m, CC BY 4.0, https://data.bev.gv.at** - whoever shows a picture
has to say so.

    python3 examples/lake/build.py WALLPAPER
    build/dai film.sheet project=examples/lake/project film=lake.film out=sheet.png
    build/dai film.render project=examples/lake/project film=lake.film out=lake.mp4

- `WALLPAPER` is the folder of the XoffiOS wallpaper project: its `prepare/` reads
  the scan, `out/valley.npz` has the trees.
- `convert.py` makes heights and places out of them, `build.py` the project from
  the recipes in `examples/models/trees` and `lake`, `lake.film` is the opening
  flight and the closing picture.
- `project/` is generated (about 35 MB) and not in git.
- Needs numpy, scipy and rasterio, only for the conversion.

Measured on an RTX 3060, `quality=ultra` and eight samples: the whole film (528
pictures of 2580x1080) 25 min, 2.9 s per picture; at 3440x1440 2.7 s in the flight and
5.7 s in the closing picture (with the heavier spruces of before). One frame of
2580x1080 takes 153 ms GPU (191 with those), 41 percent of it the lit scene with its
wood, half of it the mirrored one. 1920x1080 for a quick look:
0.45 to 0.63 s per picture (`effects=quality=medium samples=2`).

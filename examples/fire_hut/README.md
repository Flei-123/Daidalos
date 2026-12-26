# examples/fire_hut

A log cabin that burns at dusk in the snow, and an old television beside it that shows
the fire live out of a second camera: smoke, flames, sparks and snow of docs/EFFECTS.md,
a screen of docs/SCREENS.md.

    python3 examples/fire_hut/build.py
    build/dai render.shot project=examples/fire_hut/project scene=scenes/hut.daidalos out=hut.png
    build/dai film.render project=examples/fire_hut/project film=hut.film out=hut.mp4

- `build.py` (with `tools/project_builder.py`, needs numpy) writes the project, `cabin.py`
  the recipes of cabin and stump, `glass.py` cuts the front of the picture tube out of the
  television, whose model has one material for all of it.
- `licences.json` names what comes from the net, all CC0: the snow (ambientCG), the
  television (Poly Haven, Gabriel Radić). `asset.restore` fetches it.
- `project/` is generated and not in git.

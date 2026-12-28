# examples/storm_sea

A piece of an oil rig in the sea at night (docs/SEA.md): four legs, a deck, a catwalk the
waves reach. Built with the commands an agent has, no assets from outside.

    python3 examples/storm_sea/build.py
    build/dai render.shot project=examples/storm_sea/project scene=scenes/hurricane.daidalos ticks=300 out=sea.png

- Scenes `calm`, `breeze`, `hurricane`, and `rising`, in which `scripts/storm_rises.js` goes
  from the first to the last within 45 seconds.
- `rig.py` the rig, `build.py` night, sea, materials and sounds.
- `sounds/*.json` recipes of wind, rain, sea and splash, thunder comes from the template.
  Nobody has listened to them yet.
- `project/` is generated and not in git.

# Lighthouses

A 33 second film (1920x1080) with a German narrator: a tower on a rock in the night sea, its flash signature, its
Fresnel lens, a passing ship. No people; everything is made by script, sounds included.

```sh
python3 examples/lighthouse/build.py
python3 tools/make_voice_lines.py examples/lighthouse/cast.json --film examples/lighthouse/project lighthouse.film
build/dai film.check  project=examples/lighthouse/project film=lighthouse.film every=0 size=160
build/dai film.render project=examples/lighthouse/project film=lighthouse.film out=lighthouse.mp4
```

| File | Job |
|---|---|
| `build.py` | the scene: sea, sky, lamps, placing of the models, sounds, music |
| `models.py` | model recipes (rock, tower, lantern, lens, house, ship) |
| `lighthouse.film` | shots, cameras, beams, narration |
| `lighthouse.score` | music |
| `cast.json` | the narrator's voice |

The sea and wind sounds are the recipes of `examples/storm_sea`.

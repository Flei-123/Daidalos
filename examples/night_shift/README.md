# Night shift

A film of 42 seconds, "Nachtschicht": two technicians on an oil platform, and oil that runs the wrong way.
Rooms, people, lamps, sounds and score are all made by script.

```sh
python3 examples/night_shift/build.py                 # everything, into project/ (not in git)
python3 examples/night_shift/build.py room            # one step: models, room, sea or sounds
build/dai film.sheet  project=examples/night_shift/project film=night_shift.film out=sheet.png
build/dai film.render project=examples/night_shift/project film=night_shift.film out=night_shift.mp4
```

`DAI_BIN` names another engine binary. The voices are recorded with `tools/make_voice_lines.py` and `cast.json`,
the library models are fetched again from `licences.json`.

| File | Job |
|---|---|
| `night_shift.film` | shots, cameras, titles, speech, when each sound falls |
| `build.py` | the steps, and what is copied into the project |
| `stage.py` | one scene while it is built |
| `room.py`, `room_light.py` | the pump room; its power grid and the lamps of the film crew |
| `sea.py` | the platform in the storm; legs and rails come from `examples/storm_sea` |
| `shell.py`, `furniture.py`, `platform_set.py` | model recipes: walls, things in the room, the platform |
| `forms.py`, `models.py` | shared forms and materials; builds all recipes |
| `people/` | `crew.json` is what both share, `karl.json` and `mara.json` the rest |
| `sounds.py`, `night_shift.score` | sound effects and music |
| `scripts/bolt.js` | lightning at the moment a film track lifts the node `Bolt` out of the ground |

Lamps of the film crew (`KeyMara`, `RimKarl`, ...) are off in the scene; each shot switches on its own.
What glows in a model is a material of its own, so `model.glb#window_warm` hangs on a fuse and goes dark with it.

Tests of what the film leans on: `tests/agent_power.py`, `tests/agent_slime.py`, `tests/test_glass.cpp`.

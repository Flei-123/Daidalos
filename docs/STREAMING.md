# Parts of a world

A floor, a building or an area can be a scene file of its own that is attached
to the running world and taken away again, without a loading screen. Code:
`src/game/parts/`, test: `tests/agent_parts.py`, test world: `tests/parts_world.py`.

## Scene data

A node with `part` is an **anchor**:

```
dai scene.add project=P name=Cellar kind=empty position='[0,-5,0]' \
    props='{"part.file": "scenes/cellar.daidalos", "part.reach": 20}'
```

- `part.file` the scene. Its positions are relative to the anchor.
- `part.reach` metres around the anchor: the part is there while the player (or
  the camera) is inside, and leaves at 1.25 times that. 0: only when asked.

Names are how behaviours find nodes, so keep them unique across parts
(prefix them). Parts do not nest. Node ids are the same on every load, so
`kit.keep` and `store` entries keyed by node survive.

## Behaviours

`kit.parts.load(name)`, `.unload(name)`, `.auto(name)` (back to the reach),
`.state(name)` (`gone`, `loading`, `ready`, `failed`), `.ready(name)`.
`name` is the anchor's. From outside: `dai script.eval code="kit.parts.load('Cellar')"`.

A floor of `kit.lift` may say `part: "Cellar"`: the lift loads it, keeps the
door shut until it is there and lets the other floors' parts go once the doors
are closed. Doors that belong to a part are given by name.

## When things happen

The file is read and parsed on a worker thread. Nodes are attached on the game
thread 30 ticks after the request, 64 per tick, fixed bodies first; the part is
ready (its behaviours start) with the last one. The ticks never depend on the
disk: if the worker is late, that tick waits, so a replay is the same run. What
is within reach when a scene starts is there before the first picture.

Models a part needs are loaded one per picture while the worker's result waits.
One very large model can still make a slow picture: split it.

## What is remembered

On leaving: nodes that are gone stay gone, nodes that were moved or changed come
back that way (saves replay the run, so they agree). Not kept: velocities,
variables inside a behaviour (use `kit.keep`), nodes a behaviour created.

## What comes along

Physics, behaviours, lamps and the power grid, reverb zones, play-on-start
sounds, emitters, reflection boxes, walkable ground (`nav` rebakes by itself).

**Cost of a change:** the light of all parts is put together on a worker thread
and uploaded in the picture after a part comes or goes. A new reflection box is taken after that,
one cube face per picture (once, not twice as at scene start), and shown when all six are
done; boxes that stayed keep their picture, a film or still picture takes all at once.
`perf` names the parts of a picture: `render`, `reflections`, `draw`. Behaviours that tell each other things use `scene-` or `run-` keys with
`kit.share`: any other key is progress and is written to disk on every change.

**Baked light:** `light.bake` on the part's scene. The light maps are appended
to the scene's and the probe grids are sampled into one grid. The anchor must
not be turned or scaled.

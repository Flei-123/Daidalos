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

## Nothing compiles in play

A pipeline built while drawing is a hitch (a second on an empty driver cache), so all of
them are built behind a loading picture before the first one (`dai_render_warm_begin`,
`src/game/game_warm.cpp`):

- Pass features that would come on in play (steam shadow, wet, haze, decals, lamp
  shadows, area lamps, reflection boxes) are always compiled in (`SCENE_STABLE`) and
  switch off by uniforms and empty lists. Do not add a feature bit that play can flip.
- Material looks come from the loaded materials and meshes, including those of every part
  (parts are read once while loading). A new pipeline must be a `ScenePipeline` or be
  asked for in `queue_late_passes`.
- The driver's pipeline cache is kept in the user's cache folder for the next start.
- Gate: `tests/agent_warm.py` (`pipeline_build_ms` stays 0 while steam, rain, a decal and
  a floor come on).

Variants are built ahead instead of with `VK_EXT_graphics_pipeline_library`: the set a
scene can ask for is known at load time (the idea of Unreal's PSO precaching), so no
extension, second code path or slower fast linked pipeline is needed.

## The load of a scene

The same holds for a change of scene (`game.changeScene`). Work that takes longer than a
picture runs beside it (`load_beside`, `dai::run_beside`) or calls `loading_step` between its
pieces; it must not touch the renderer from the other thread. The first few game pictures are
drawn while the loading picture is still up, so their uploads do not reach the player.
Geometry goes to the card in portions while loading (`dai_render_uploads_step`, a loading
picture carries one too), so no frame has to take a whole scene (`tests/test_upload_portions.cpp`).
A geometry buffer that has to grow moves on the card (`vk_replace_card_buffer`): what is in it is
never sent again and nobody waits; the old buffer is freed with the frame that copied it.
Its CPU copy never moves either (`src/dai_range_store.hpp`): one long vector was copied as a
whole each time it grew, 150 ms for a park. Model files are read beside, big working buffers
(a far card's samples) are made by the worker, and a new run keeps the font atlases of the last
(`tests/test_range_store.cpp`, `tests/test_uikit.cpp`).
The warm-up pictures at the end of a load draw a growing part of the scene each, so that no single
one pays for everything the card meets for the first time.
`perf` reports each load as `loads[].longest_gap_ms` and late ticks as `slow_frames`
(gate: `tests/agent_loading_gaps.py`).

The window opens before anything of the scene is loaded (`Options::on_renderer`) and a loading
picture is shown every few milliseconds (`src/game/loading.cpp`). Pictures of models and project
materials are announced first and prepared several at once on worker threads; the loading thread
only uploads them, in the same order as ever, so films and tests see the same result. The log
says `loading: N pictures in S s, longest gap M ms`; `tests/agent_loading.py` holds it under
100 ms on an idle machine. Leaving a scene releases what only it used
(`src/game/scene_resources.cpp`).


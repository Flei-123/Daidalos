# include/kit

Ready made JavaScript parts (`kit.*`) for behaviours: movement, first person, camera, senses, creatures,
usable things and inventory, hiding places and rides, tunes, captions, goals and checkpoints, clips, menus
(lists in `menu.inl`, a game's title and pause in `game_menu.inl`, choices in `settings.inl`).

- `net.inl`: co-op rooms joined by a lobby code (docs/NETWORK.md).
- `cutscene.inl`: a film file played in the running game (docs/FILM.md).
- `swim.inl`: swimming, diving and breath, called by `kit.stride` (docs/DIVING.md).
- `vehicle.inl`: driving a vehicle, its marks and sounds (docs/SCRIPTING.md, Vehicles). Test: `tests/agent_vehicle.py`.
- `leak.inl`: jet and cracked glass of a hole under water (docs/DIVING.md).
- `parts.inl`: parts of the world that load while the game runs (docs/STREAMING.md).
- `destruction.inl`: breakable structures, wildfire and craters (docs/DESTRUCTION.md). Test: `tests/agent_destruction.py`.
- `tentacle.inl`: long joint chains that reach and wrap, chains on a spline (docs/FIGURES.md). Test: `tests/agent_tentacle.py`.
- `cad.inl`: exact parts from sketches; the kernel is only in the agent tool (docs/CAD.md). Test: `tests/agent_cad.py`.
- `cruise.inl`: large bodies that swim or fly along points (docs/FIGURES.md).
- Each `kit.<name>` is defined once (`tools/check_kit_names.py`, run by build.sh).
- `power.inl`, `flashlight.inl`, `eyes.inl`: power grid, hand torch, adapting eyes (docs/POWER.md).
- Reached through `include/dai_prelude.h`, so every host of behaviours has them.
- Each file is one raw string. `core.inl` (first), `ui.inl` and `creatures.inl` are part of the prelude; every
  other part is listed in `include/kit_parts.h` and compiled when a script first touches one of its names
  (`loader.inl`), so it must only define `kit.<name>`, each at the start of a line. Test: `tests/test_kit_load.cpp`.
- The playtest bot reads `scene-usables`, `scene-uses`, `scene-held` and `run-inventory`
  (`src/game/game_usables.cpp`): change both together.
- Everything reads input through `input.key`, so replays and the playtest bot drive it.
- `scene-` store keys carry what parts tell each other (noises, uses), so a
  rewind rebuilds it.
- `lift.inl`, `gangway.inl`, `valve.inl`: moving machinery (docs/MOVING.md); the first two
  are called from `moveFloors()`.
- `creatures.inl` only hands on `kit.sees`, `kit.noise`, `kit.hears`, `kit.goTo`,
  `kit.halt`, `kit.enemy` and `kit.posture`: they are native, `src/creature/`. Every behaviour
  has its own copy of what is written here, so whatever many nodes run every
  tick belongs there, not into JavaScript.
- Tests: `tests/agent_kit.py`, `tests/agent_enemy.py`,
  `tests/agent_menu.py`, `tests/agent_moving.py`, `tests/agent_use.py`, `tests/agent_first_person.py`, `tests/agent_story.py` (part of `tests/test_agent.py`). Reference: `docs/GAME_API.md`.

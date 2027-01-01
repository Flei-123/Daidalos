# src/game

The game session: one project, loaded and running, with no editor code. It is
what ships (`examples/runtime_main.cpp`) and what agents drive (`src/agent/`),
so both behave the same.

- Entry point: `game.hpp` (start, begin_play, step/advance, render_frame, stop).
- `game_script*.cpp` behaviours and their hosts, `game_scene_load.cpp` VFS and
  prefabs, `game_renderer/_camera/_materials/_lights/_hud/_fonts/_postfx.cpp` the picture,
  `game_baked_light.cpp` puts the `.light` file of a scene on,
  `inspection_light.cpp` lights pictures neutrally, whatever the scene does (`scene.check`),
  `game_sky.cpp` loads a photographed sky, `game_reflections.cpp` has the
  reflection probes taken (docs/LIGHTING.md),
  `game_land.cpp` which nodes are terrain, water, scatters, sky and air, and
  the ground for the physics; `game_ground.cpp`, `game_water.cpp`,
  `game_scatter.cpp`, `game_air.cpp` show them (docs/LAND.md, `src/land/`),
  `game_glow.cpp` edge-lit glass, its shape from `glow_plate.cpp` (docs/LIGHTING.md),
  `game_audio.cpp` sound: the bank, autoplay sources, offline capture;
  `game_audio_host.cpp` the `audio.*` calls of behaviours;
  `game_voice.cpp` the `voice.*` calls (synthesised lines);
  `game_sound_scene.cpp` sounds in the world: following nodes, walls (`sound_path.*`), reverb
  zones (formats: docs/SOUND.md, gate: tests/agent_sound_events.py).
- `game_ride.cpp` + `ride/` riders on moving floors, `game_float.cpp` + `float/` floating
  nodes (docs/MOVING.md).
- `game_lamp_groups.cpp` dims the lamp groups of the baked light, `game_eyes.cpp`
  adapts the exposure (`kit.eyes`), `power/` is the power grid (docs/POWER.md).
- `game_cutscene.cpp` hooks a sequence of `src/film/live/` into tick, camera and
  input, `cutscene_calls.cpp` is `kit.cutscene`. Test: `tests/agent_cutscene.py`.
- `sea/` waves, storm, lightning and spray (docs/SEA.md).
  `slime/` thick masses in pipes and on walls (docs/SLIME.md).
- `destruction/` structures that break and fall, `wildfire/` fire over the ground,
  `land_edit.*` craters (docs/DESTRUCTION.md).
- `game_net.cpp` the `net.*` calls of `kit.net`, co-op rooms over `src/net/`
  (docs/NETWORK.md, test: `tests/agent_coop.py`).
- `timeline.*` the recorded inputs, `game_inputs.cpp` the only way in,
  `game_history.cpp` checksum, state files and seek; `game_api.cpp` the `game.*`
  calls and saves, `game_shell.cpp` pause, quit and what a menu changes, `still_picture.*` the world behind a menu, drawn once,
  `game_feel.cpp` shake, hit stop and bursts, `game_emitters.cpp` nodes
  that burn, smoke and snow (docs/EFFECTS.md).
- `game_screens.cpp` screens that show a live picture, `screen_views.cpp` what they show
  and who sees them (docs/SCREENS.md), `mirrors.cpp` the ones that mirror (docs/MIRRORS.md).
- `texture_ahead.cpp` compresses the textures of the scenes to come on quiet threads while
  one runs (`Options::prepare_ahead`); those of the scene itself: `loading.cpp`.
- `game_scene_change.cpp` `game.changeScene`: a fresh world per scene, one
  clock (`run_tick()`) and the `run-` keys across them.
- `loading.cpp` the load of a scene as it is seen: loading picture, longest gap, pictures
  announced for worker threads (`scene_names.cpp` says which; gate: tests/agent_loading.py).
- `scene_resources.cpp` what a scene held in the renderer goes when the run leaves it, what the
  next one names stays loaded (gate: tests/agent_scene_memory.py).
- `gamepad.*` one pad's state and dead zones; `gamepad_xinput.cpp`,
  `gamepad_evdev.cpp` read it (tests: `tests/test_gamepad.cpp`,
  `tests/agent_gamepad.py`). It reaches the game through `game_inputs.cpp`;
  `game_pad_calls.cpp` answers `input.pad()`.
- `game_nav.cpp` the walkable ground of the running scene for `nav.*`.
- `figure/` special ways of the scene (`way.*`) and `kit.figure` (docs/FIGURES.md).
- `staging.hpp` (`game_staging.cpp`, `game_poses.cpp`, `restart_take` in
  `game_history.cpp`) is how `src/film/` directs a running game: takes,
  property writes, clip poses, node sizes.
- `between/` what the world looks like between two ticks, for films.
- `game_state.hpp` is private to this folder.
- Behaviour API: `docs/GAME_API.md`; ready made parts in `include/kit/`.
- Tests: `tests/test_agent.py` (with `agent_history.py`, `agent_kit.py`, `agent_scene_change.py`, `agent_land.py`, `agent_light.py`, `agent_fire.py`, `agent_screens.py`, `agent_tools.py`); gate `tools/check_core_headless.sh` (no editor
  symbols); `tools/oddjobs_check.py` plays a full game through the runtime.

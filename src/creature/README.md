# src/creature

What creatures perceive, how they walk and what they decide: the native side of
`kit.sees`, `kit.noise`, `kit.hears`, `kit.goTo`, `kit.halt`, `kit.enemy` and `kit.posture`.

- `creature.hpp` everything callers need; options with their defaults.
- `senses.cpp` seeing and hearing, `walk.cpp` one tick towards a goal,
  `enemy.cpp` patrol, investigate, chase, search, give up.
- `traverse.cpp` one tick along a ladder, vent, leap, ledge or lift (docs/FIGURES.md).
- `world.*` the world as a creature meets it: the hosts bound to its script. The
  same code runs in the game and in the editor's preview, which has no game host:
  there nothing blocks the view and ways are straight.
- An enemy tells the scene its mood and senses (`scene-creature-<node>`) every quarter second, which is how the
  playtest bot (`src/agent/playtest_caution.*`) keeps out of its way.
- Called by `src/dai_script_creatures.cpp` only. Each script keeps its creatures'
  memory (`Memory`), so a rewind starts them over; noises travel through the store
  (`scene-noise`), which every script of the scene shares.
- Compiled without fused multiply-add: a creature acts the same on every machine.
- Tests: `tests/agent_enemy.py`, `tests/agent_kit.py`, `tests/agent_nav.py`.
  Reference: `docs/GAME_API.md`.

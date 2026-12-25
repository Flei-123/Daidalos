# include/kit

Ready made JavaScript parts (`kit.*`) for behaviours: movement, camera, ways on foot, senses, creatures,
usable things and inventory, menus.

- Included by `include/dai_prelude.h`, so every host of behaviours has them.
- `core.inl` must load first; each file is one raw string that the prelude appends.
- The playtest bot reads `scene-usables`, `scene-uses` and `run-inventory`
  (`src/game/game_usables.cpp`): change both together.
- Everything reads input through `input.key`, so replays and the playtest bot drive it.
- `scene-` store keys carry what parts tell each other (noises), so a rewind
  rebuilds it.
- Tests: `tests/agent_kit.py`, `tests/agent_enemy.py`,
  `tests/agent_use.py` (part of `tests/test_agent.py`). Reference: `docs/GAME_API.md`.

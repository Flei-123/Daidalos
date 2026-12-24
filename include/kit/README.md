# include/kit

Ready made JavaScript parts (`kit.*`) for behaviours: movement, camera, enemies, menus.

- Included by `include/dai_prelude.h`, so every host of behaviours has them.
- `core.inl` must load first; each file is one raw string that the prelude appends.
- Everything reads input through `input.key`, so replays and the playtest bot drive it.
- Tests: `tests/agent_kit.py` (part of `tests/test_agent.py`). Reference: `docs/GAME_API.md`.

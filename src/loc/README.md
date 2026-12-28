# Localisation

What a player reads, in their language (docs/UI.md). Public: `include/dai_loc.h`.

- `catalog.cpp` - table chain `de-AT -> de -> en -> key`, `{name}` arguments, engine words
- `plural.cpp` - CLDR plural categories
- `check.cpp` - `loc.check`: sources against tables
- `pseudo.cpp` - the pseudo language `qps`
- `words/` - the engine's own `ui.*` tables; a project's tables win

Callers: `src/game/game_strings.cpp`, `src/game/game_loc_fit.cpp`,
`src/agent/commands/cmd_loc.cpp`. Tests: `tests/test_loc.cpp`, `tests/agent_ui.py`.

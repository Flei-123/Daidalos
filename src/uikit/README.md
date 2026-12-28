# UI core

The one UI of a game: a tree of plain data in; layout, focus, scrolling, animation and
triangles out. Public: `include/dai_uikit.h` (no script engine, no layout library in it).
Usage: `docs/UI.md`.

- `node.cpp` - the plain data tree
- `style.cpp`, `style_values.cpp`, `default_style.inl` - style sheets (fss subset), built in look
- `fonts.cpp`, `rich_text.cpp` - fonts per size, wrapping
- `build.cpp` - tree plus styles to boxes, state kept per id
- `layout.hpp`, `layout_clay.cpp` - layout behind an interface; Clay (`thirdparty/clay/`) is the only user
- `painter.cpp`, `paint.cpp`, `paint_ops.cpp` - boxes to triangles
- `input.cpp` - pointer, focus, pad navigation, actions
- `context.cpp` - one UI instance: views, frames, clocks
- `dump.cpp` - `ui.dump`

Callers: `src/dai_script_ui.cpp` (binding), `src/game/game_ui.cpp`, `src/hud/`.
Tests: `tests/test_uikit.cpp`, `tests/test_hud.cpp`, `tests/agent_ui.py`;
gate `tools/check_ui_ways.py`.

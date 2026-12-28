# src/hud

The HUD components of a scene (Text, Image, Button) as elements of the one UI (`src/uikit/`).

- `hud_tree.cpp`: a component as a UI root (`dai_hud_declare`), used by the game and the editor.
- `hud_editor.cpp`: the same drawn into the editor's `dai_ui`, with rectangles to pick and drag.
- `hud_vars.cpp`: `{name}` in a label.

Tests: `tests/test_hud.cpp`, `tests/agent_screens.py`.

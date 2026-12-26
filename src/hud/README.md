# src/hud

The in-game HUD (Text, Image, Button components). Engine side: used by the
shipped runtime (`src/game/`), the agent tool and the editor's Game view.

- Entry point: `dai_hud_draw()` in `hud_draw.cpp`, declared in `include/dai_hud.h`.
  `dai_hud_draw_screen()` draws what is on a screen in the scene (docs/SCREENS.md).
- `hud_state.cpp` rectangles/picking/host hooks, `hud_button.cpp` buttons,
  `hud_richtext.cpp` markup and wrapping.
- Tests: `tests/test_hud.cpp`, gate `tools/check_core_headless.sh`.

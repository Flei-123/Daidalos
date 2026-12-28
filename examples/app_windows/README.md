# App windows on a screen

A monitor in a scene with windows that open, move and close. Everything is one `ui.show` tree on
the screen `Monitor` (docs/UI.md, docs/SCREENS.md): positions come from the clock, appearing and
leaving from `transition` and `rise` in `ui.fss`. A film of the scene shows the same windows.

    examples/app_windows/build.py /tmp/desk
    dai render.shot project=/tmp/desk scene=scenes/desk.daidalos out=/tmp/desk.png

Checked by `tests/agent_ui.py`.

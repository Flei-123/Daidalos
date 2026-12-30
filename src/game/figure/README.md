# src/game/figure

Special ways of the running scene and the bodies of figures (docs/FIGURES.md).

- `ways.*` reads `way.*` off the nodes, routes over them, finds moving floors;
  `way_calls.cpp` is what walkers ask (`src/creature/`).
- `figure.hpp`, `figure_calls.cpp` (`kit.figure`), `figure_pose.cpp` clip plus
  feet, hands and head; the arithmetic lives in `src/figure/`.
- `tentacle.hpp`, `tentacle_calls.cpp` (`kit.tentacle`), `tentacle_pose.cpp`
  between skeleton and chain, `tentacle_world.cpp` what it may not pass.
- Tests: `tests/agent_figures.py`, `tests/test_figure.cpp`, `tests/agent_tentacle.py`.

# src/figure

The body of a figure as pure arithmetic: `stride.*` walking by the way covered and
the closing step of a stop (`tests/test_stride.cpp`), `gait.*` where feet (or a crawler's hands)
stand and swing, `rig.*` two-bone reach, look-at and an upper body layer on a
sampled pose. No engine state.

`stride.*` walks by distance and closes a step, `gait_measure.*` reads contacts and travel
from sampled feet, `foot_lock.*` keeps a planted foot where it came down. Test:
`tests/test_stride.cpp`.

Called by `src/game/figure/` (`kit.figure`, docs/FIGURES.md). Test:
`tests/test_figure.cpp`.

Long chains: `tentacle.*` (the step and its wave), `tentacle_shapes.cpp` (what
each behaviour wants, one row per `Want`), `tentacle_solve.cpp` (lengths, bends,
shapes), `solids.*` (ball against primitive), `spline.hpp` (a curve through
control points and a chain lying on it; `src/modelling/spline_clip.cpp` uses it too). Called by
`src/game/figure/tentacle_calls.cpp`. Test: `tests/test_tentacle.cpp`.

Secondary motion: `spring` (chains and body capsules), `inertial` (clip switches),
`lean` (weight and blows). Called by `src/game/game_secondary.cpp` and
`src/game/pose_mix.cpp`. Test: `tests/test_secondary.cpp`, `tests/agent_secondary.py`.

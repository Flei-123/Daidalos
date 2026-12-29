# src/figure

The body of a figure as pure arithmetic: `gait.*` where feet (or a crawler's hands)
stand and swing, `rig.*` two-bone reach, look-at and an upper body layer on a
sampled pose. No engine state.

Called by `src/game/figure/` (`kit.figure`, docs/FIGURES.md). Test:
`tests/test_figure.cpp`.

Secondary motion: `spring` (chains and body capsules), `inertial` (clip switches),
`lean` (weight and blows). Called by `src/game/game_secondary.cpp` and
`src/game/pose_mix.cpp`. Test: `tests/test_secondary.cpp`, `tests/agent_secondary.py`.

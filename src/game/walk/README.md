# src/game/walk

Walk clips on moving nodes, one way for the running game and for films. The clip
time follows the way the node has gone (`speed` of the clip's extras), a stop ends
in a closing step into the idle clip, and each foot that comes down (the clip's
`contacts`, begun when the ankle reaches the ground: `footfalls.*`) is a touch `touch_<ground>_step`.

Entry points: `update_walks` (every tick, `game.cpp`), `walk_pose` (`game_poses.cpp`).
The math is `src/figure/stride.*`. Tests: `tests/test_stride.cpp`, `tests/agent_film_figures.py`.

# src/game/walk

Walking figures do not slide, one way for the running game and for films.

- `clip_gait.*` measures every clip of a model with legs once (contacts, travel speed):
  recipe, library and foreign clips alike. `legs.*` finds the two or four legs by their
  joints and moves them with two bone IK.
- `walk_track.cpp` (every tick): the clip time follows the way the node has gone; a
  foot that comes down is a touch `touch_<ground>_step` and is locked (`lock_feet.*`).
- `walk_pose.cpp` (every picture): the start blend, the closing step into `idle`, the locks.

Entry points: `update_walks` (`game.cpp`), `walk_pose` (`game_poses.cpp`).
The math is `src/figure/{stride,gait_measure,foot_lock}.*`. A released foot is back on its
clip by the time the clip plants it again (`share_until_planted`), so the times follow the
cadence of the walk and not the clock.
Tests: `tests/test_stride.cpp`, `tests/agent_noslide.py` (table: `tests/noslide_measure.py`),
`tests/agent_film_figures.py`.

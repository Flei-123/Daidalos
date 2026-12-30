# src/motion

Motions for bipeds: read foreign animation files, put them on any figure, keep a library.

- Entry points: `api.hpp`; commands `src/agent/commands/cmd_motion*.cpp`; model recipes (`src/modelling/clips.*`).
- Skeleton and names: `joints.*`, `names.*`, `rig.*`. Reading: `glb_read.cpp`, `source*.cpp`.
- `quadruped_walk.cpp`: the computed walk of four legged figures (the library is biped only): gait and legs.
  `quadruped_trunk.cpp` moves the body from the same footfalls, `quadruped_posture.cpp` poses and keys nodes.
- Transfer: `retarget.cpp`, then `feet.cpp` (planting) and `arms.cpp` (hands out of the body).
- Library: `clip_file.cpp` (`.dmc`), `library.cpp`, `search.cpp`, `check.cpp`.
- Editing a motion: `edit.cpp` (mirror, cut, loops), `combine.cpp` (upper body of one on the legs of another).
- `lips/`: mouth shapes from speech.
- `autorig/`: `model.rig`, a skeleton for a model that has none.
- Tests: `tests/test_motion.cpp`, `tests/agent_rig.py` (rig and four legged walk). Manual: `docs/MOTION.md`.

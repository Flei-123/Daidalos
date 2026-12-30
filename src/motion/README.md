# src/motion

Motions for bipeds: read foreign animation files, put them on any figure, keep a library.

- Entry points: `api.hpp`; commands `src/agent/commands/cmd_motion*.cpp`; model recipes (`src/modelling/clips.*`).
- Skeleton and names: `joints.*`, `names.*`, `rig.*`. Reading: `glb_read.cpp`, `source*.cpp`.
- `quadruped_walk.cpp`: the computed walk of four legged figures (the library is biped only).
- Transfer: `retarget.cpp`, then `feet.cpp` (planting) and `arms.cpp` (hands out of the body).
- Library: `clip_file.cpp` (`.dmc`), `library.cpp`, `search.cpp`, `check.cpp`.
- Editing a motion: `edit.cpp` (mirror, cut, loops), `combine.cpp` (upper body of one on the legs of another).
- `lips/`: mouth shapes from speech.
- `autorig/`: `model.rig`, a skeleton for a model that has none.
- Tests: `tests/test_motion.cpp`. Manual: `docs/MOTION.md`.

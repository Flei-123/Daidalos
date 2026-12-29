# src/motion/autorig

`model.rig`: a .glb without a skeleton in, a skinned one out (biped or quadruped).

- `rig_glb.cpp` reads and writes the file; materials and other parts stay.
- `fit_biped.cpp`, `fit_quadruped.cpp` place the joints from the shape; the biped
  has to hold its arms away from the body (T or A pose).
- `weigh.cpp` binds with `src/modelling/skin`; small loose pieces stay rigid.
- Caller: `cmd_motion_rig.cpp`. Test: `tests/agent_motion.py`.

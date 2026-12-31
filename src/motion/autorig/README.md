# src/motion/autorig

`model.rig`: a .glb without a skeleton in, a skinned one out (biped or quadruped).

- `rig_glb.cpp` reads and writes the file; materials and other parts stay. The body
  is fitted facing +Z at one height, so files may be turned and in any unit.
- `facing.cpp` reads from the shape which way it looks and on how many legs it stands.
- `fit_biped.cpp`, `fit_quadruped.cpp` place the joints from the shape; the biped
  has to hold its arms away from the body (T or A pose).
- `weigh.cpp` binds with `src/modelling/skin`; small loose pieces stay rigid.
- Callers: `cmd_motion_rig.cpp`. A four legged figure walks by `../quadruped_walk.cpp`.
- Tests: `tests/agent_rig.py` (cracks as numbers, `tests/glb_skinning.py`).
  Foreign models: `tools/rig_probe/`.

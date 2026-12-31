# src/cad/export: files

`step.cpp` (ISO 10303-21, AP214), `stl.cpp` (binary, mm), `glb.cpp` (engine units,
for `cad.render`). Called through `save_part` (`../cad.hpp`). Tests: `tests/test_cad.cpp`
reads STEP and STL back; `tests/agent_cad.py` opens STEP in FreeCAD.

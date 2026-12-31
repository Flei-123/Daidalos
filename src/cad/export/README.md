# src/cad/export: files

`step.cpp` (ISO 10303-21, AP214): product structure, places and colours; `step_solid.cpp` the exact
faces of one part; `step_text.cpp` numbering of the lines. `stl.cpp` (binary, mm). `glb.cpp` (engine
units, a node and a material for each placed part). `file.cpp` picks by ending. Called through
`save_part` (`../cad.hpp`) and `save_assembly` (`../assembly.hpp`). Tests: `tests/test_cad.cpp` reads
STEP and STL back; `tests/agent_cad.py` opens STEP in FreeCAD.

# src/cad/sketch: the 2D part

Loops of lines and arcs (`profile.*`, `chain.*`), ready made shapes (`shapes.cpp`,
`path.cpp`) and drawings pinned down by constraints (`constraints.*`, one table of
kinds in `constraint_kinds.cpp`, solver in `solver.*`). Entry: `read_sketch`
(`sketch.hpp`), called by `../features.cpp`. Test: `tests/test_cad.cpp`.

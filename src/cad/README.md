# src/cad: the CAD kernel

Exact solids from sketches, in millimetres. Only the agent tool links it (group
`cad` of `tools/sources.txt`); games do not carry it. Recipes: `docs/CAD.md`.

- Front door `cad.hpp` (`build_part`, `save_part`); callers: `src/agent/commands/cmd_cad.cpp`,
  `src/agent/cad_script.cpp` (`kit.cad`, `include/kit/cad.inl`).
- `recipe.*`, `expression.*`: reading numbers and formulas. `features.*`: the feature list.
- `assembly.*`: parts placed in nested groups, what they weigh, where they run into each other.
- `sketch/` 2D, `solid/` bodies and booleans, `brep/` exact faces, `export/` files.
- Own kernel on purpose: no foreign code, small. It can be replaced: exporters and
  measurements read only `brep/brep.hpp`.
- How a solid stays exact: solids are faceted with every polygon tagged by its true
  surface; the blockout boolean (`include/dai_blockout_csg.h`) decides what
  remains; `brep/` moves the corners back onto the surfaces and rebuilds faces,
  lines, circles and ellipses from the tags.
- Tests: `tests/test_cad.cpp` (formulas, assemblies, STEP and STL read back), `tests/agent_cad.py`
  (commands and scripts; opens the STEP in FreeCAD when `FREECADCMD` is set).

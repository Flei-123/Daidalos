# daitex

Procedural surfaces: a `.daitex` node graph in, texture maps out. The only place
in the engine that draws a pattern. Format and nodes: `docs/DAITEX.md`.

| File | Job |
|---|---|
| `graph` | the file: parsing, channels, warnings |
| `nodes.cpp` | the table of node types; parser, inspector and docs read it |
| `nodes_generate`, `nodes_scatter`, `nodes_shape`, `nodes_mark`, `nodes_combine`, `nodes_filter`, `nodes_image` | one function per node type |
| `bake` | runs a graph: float surfaces, 8 bit maps |
| `maps` | the maps as files, their digest, a preview |
| `library`, `library/*.inc` | the templates that ship |
| `math.hpp`, `image.hpp` | integer hash, periodic lattice, wrapped sampling |

Callers: `include/dai_daitex_host.inl` (editor), `src/agent/commands/cmd_texture.cpp`,
`src/modelling/texture.cpp`.

Rule: the same bytes on every machine and from any number of cores. No libm
beyond `sqrt`, `floor` and `ceil`, no fused multiply-add (`tools/build_texture_objs.sh`), a row
only writes itself (`src/dai_parallel.hpp`).

Tests: `tests/test_daitex.cpp`, `tests/test_daitex_surfaces.cpp`, `tests/test_daitex_marks.cpp`, `tests/test_daitex_pictures.cpp`,
`tests/test_agent.py` (commands).

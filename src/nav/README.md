# src/nav

Walkable ground and paths over a world's collision (`include/dai_nav.h`). Our
own layered grid, no third-party library: it needs no triangle mesh tooling,
bakes from the convex collision shapes and the terrain, blocks and frees cells
for moving obstacles without rebaking, and is deterministic with integer costs.

- `nav_solid.*` shapes to triangles, triangles to grid columns.
- `nav_grid.*` spans, standing places, links (steps, ramps), agent margin.
- `nav_search.cpp` nearest node, A*, straightening.
- `way_kinds.hpp` the table of special ways, `nav_links.*` routes over them,
  `nav_floor.cpp` a grid per moving floor.
- `nav_world.cpp` the C API: which bodies count, when to bake, what blocks.
- `nav_paint.cpp` the map as a picture.

Part of the core (`build/libdaidalos.a`); callers: `src/game/game_nav.cpp`,
`src/agent/commands/cmd_nav.cpp`. Tests: `tests/test_nav.cpp`,
`tests/agent_nav.py`.

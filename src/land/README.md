# src/land

Terrain and scattered models as data: read, asked and made into what the
renderer takes. No scene, no game state; what the nodes mean is `docs/LAND.md`.
Callers: `src/game/game_land.cpp` (which nodes, physics), `game_ground.cpp`,
`game_scatter.cpp`, `game_air.cpp`.

| File | |
|---|---|
| `heightmap.cpp` | heights and layer weights out of a file; height and steepness of the ground on the triangles that are drawn and collided with |
| `scatter_rules.cpp` | places by rule or from a file |
| `sky_stops.cpp` | the colours of a painted sky as text |
| `far_card.cpp`, `card_drawing.cpp` | the far stage of a model: drawn on the CPU from three sides into one cut out picture with normals, stood up as ten triangles |

Drawing is the renderer's: `src/rhi_vulkan_terrain.cpp`, `rhi_vulkan_water.cpp`,
`rhi_vulkan_scatter.cpp`.

Rules:
- the same input gives the same places and pictures, on every machine and in any
  order: films jump to a moment,
- the diagonal of a cell runs from (1,0) to (0,1), as in the terrain mesh and in
  the physics.

Tests: `tests/test_land.cpp` (no GPU), `tests/test_scatter.cpp`,
`tests/agent_land.py` (through `build/dai`, part of `tests/test_agent.py`).

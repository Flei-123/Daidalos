# src/cad/brep: from facets back to exact geometry

`soup.*` welds the boolean's polygons, `recover.cpp` finds faces, edges and loops,
`project.*` moves corners onto surfaces, `curves.*` and `spline.*` name the edges,
`triangulate.*` makes the mesh, `measure.*` integrates it. Called by `../part.cpp`.
Test: `tests/test_cad.cpp`.

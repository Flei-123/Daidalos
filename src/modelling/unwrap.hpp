// Automatic UV atlas (xatlas, MIT).
#ifndef DAI_MODELLING_UNWRAP_HPP
#define DAI_MODELLING_UNWRAP_HPP

#include "mesh.hpp"

#include <string>

namespace daimodel {

/* Gives the mesh UVs in 0..1 without overlaps, sized for a texture of
 * `resolution` texels. Vertices on chart seams are duplicated; `source` (one
 * entry per triangle) keeps its order because triangles are not reordered. */
bool unwrap(TriMesh &m, int resolution, std::string *err);

/* A second UV set next to the one a mesh already has: new corners that point
 * at the old ones. Coordinates are in texels of the shared atlas. */
struct ChartedLevel {
    std::vector<uint32_t> source;   /* the original vertex of every new one */
    std::vector<Uv>       texel;
    std::vector<uint32_t> idx;      /* same triangles in the same order */
};
struct LevelCharts {
    uint32_t width = 0, height = 0;     /* texels */
    std::vector<ChartedLevel> levels;
};

/* Lays the charts of several meshes (levels of detail) into one atlas at a
 * fixed density instead of a fixed size. */
bool unwrap_levels(const std::vector<TriMesh> &levels, double texels_per_unit, uint32_t padding,
                   LevelCharts *out, std::string *err);

} // namespace daimodel

#endif

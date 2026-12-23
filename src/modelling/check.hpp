// Mesh health report: holes, non manifold edges, triangle count and stretched
// UVs, each with a location so that an agent can go and fix it.
#ifndef DAI_MODELLING_CHECK_HPP
#define DAI_MODELLING_CHECK_HPP

#include "mesh.hpp"

#include <string>

namespace daimodel {

struct Hole {
    V3     centre;
    size_t edges = 0;
};

struct Stretch {
    V3     centre;
    double ratio = 1;   /* longest / shortest direction of the UV mapping */
};

struct CheckReport {
    size_t triangles = 0, vertices = 0;
    size_t open_edges = 0, nonmanifold_edges = 0, flipped_edges = 0, degenerate = 0;
    size_t stretched_triangles = 0;
    /* No UV area at all. Intended for colour ramp materials, whose UVs are a
     * lookup and not a surface mapping; a defect everywhere else. */
    size_t collapsed_uv_triangles = 0;
    bool   has_uv = false;
    V3     lo, hi;
    std::vector<Hole>    holes;          /* one per boundary loop   */
    std::vector<V3>      nonmanifold_at;
    std::vector<V3>      flipped_at;
    std::vector<Stretch> stretched;      /* the worst ones first    */
    std::vector<V3>      collapsed_uv_at;

    bool clean() const { return !open_edges && !nonmanifold_edges && !flipped_edges; }
};

/* Positions are welded first: a UV seam is not a hole. */
CheckReport check_mesh(const TriMesh &m);

std::string to_json(const CheckReport &r);

} // namespace daimodel

#endif

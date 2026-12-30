// Faces that lie in one plane, look the same way and overlap: they flicker.
// One rule for model.build, which settles them, and scene.check.
#ifndef DAI_MODELLING_COPLANAR_HPP
#define DAI_MODELLING_COPLANAR_HPP

#include "mesh.hpp"

#include <vector>

namespace daimodel {

struct Shared {
    size_t a = 0, b = 0;           /* meshes, a < b                         */
    size_t triangle_a = 0, triangle_b = 0;
    double area = 0;               /* m2 of overlap                         */
    V3     at, normal;             /* middle of the overlap, on b's plane   */
};

// Every overlapping pair of faces of different groups, `groups[i]` of mesh i.
std::vector<Shared> shared_faces(const std::vector<const TriMesh *> &meshes, const std::vector<size_t> &groups);

// Sinks the faces of an earlier group just below those of a later one that they
// share a plane with. Returns how many pairs of meshes needed it.
int settle_shared_planes(const std::vector<TriMesh *> &meshes, const std::vector<size_t> &groups);

}  // namespace daimodel

#endif

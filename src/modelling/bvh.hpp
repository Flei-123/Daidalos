// Ray and closest point queries against a triangle mesh, for baking, ambient
// occlusion and for seating scattered elements on a body.
#ifndef DAI_MODELLING_BVH_HPP
#define DAI_MODELLING_BVH_HPP

#include "mesh.hpp"

#include <functional>

namespace daimodel {

struct Hit {
    double   t = 0;                /* ray: distance | closest: distance  */
    uint32_t triangle = 0;
    double   u = 0, v = 0;         /* barycentric weights of corner 1, 2 */
    V3       point;
};

class Bvh {
public:
    explicit Bvh(const TriMesh &mesh);

    /* Nearest hit in (0, max_t). */
    bool ray(V3 origin, V3 dir, double max_t, Hit *hit) const;
    bool occluded(V3 origin, V3 dir, double max_t) const;
    /* Distance along dir to the last surface within max_t, 0 when there is none. */
    double way_out(V3 origin, V3 dir, double max_t) const;
    /* Nearest point within max_distance. */
    bool closest(V3 p, double max_distance, Hit *hit) const;
    /* The same among the hits that `accept` likes. */
    bool closest(V3 p, double max_distance, const std::function<bool(const Hit &)> &accept, Hit *hit) const;

    const TriMesh &mesh() const { return mesh_; }

private:
    struct Node {
        V3       lo, hi;
        uint32_t first = 0;    /* leaf: first triangle | inner: left child */
        uint32_t count = 0;    /* 0 marks an inner node                    */
        uint32_t right = 0;
    };
    uint32_t build(uint32_t begin, uint32_t end);
    template <class Visit> void traverse(Visit &&visit) const;
    template <class Accept> bool closest_of(V3 p, double max_distance, Accept &&accept, Hit *hit) const;

    const TriMesh        &mesh_;
    std::vector<uint32_t> order_;
    std::vector<V3>       centre_;
    std::vector<Node>     nodes_;
};

} // namespace daimodel

#endif

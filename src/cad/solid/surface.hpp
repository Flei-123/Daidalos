// The exact surfaces a solid is bounded by. Meshes are only how the kernel finds
// out which parts of them remain; lengths and exports come from these.
#ifndef DAI_CAD_SURFACE_HPP
#define DAI_CAD_SURFACE_HPP

#include "../geometry.hpp"

#include <vector>

namespace daicad {

struct Surface {
    enum Kind { PLANE, CYLINDER, CONE, SPHERE, TORUS };
    Kind   kind = PLANE;
    V3     origin = v3(0, 0, 0);    /* on the axis; the apex of a cone, the centre of sphere and torus */
    V3     axis = v3(0, 0, 1);      /* unit; the normal of a plane; towards growing radius on a cone */
    double radius = 0;              /* cylinder, sphere; the major radius of a torus */
    double minor = 0;               /* torus */
    double half_angle = 0;          /* cone, radians */

    /* Signed distance, positive on the side the natural normal points to: along a
     * plane's axis, away from the axis or centre line otherwise. */
    double distance(V3 p) const;
    V3     gradient(V3 p) const;        /* unit; zero where undefined (apex, axis) */
    /* Angle around the axis from reference_direction(axis), in [0, 2 pi). */
    double angle(V3 p) const;
};

/* One description per surface, so equal ones compare equal. */
Surface canonical(Surface s);
bool same_surface(const Surface &a, const Surface &b);
Surface moved(const Surface &s, const Rigid &by);

/* Every surface of a part, and which face patch of it a polygon belongs to. A tag
 * stands for one (surface, patch) pair. */
class SurfaceTable {
public:
    int tag(const Surface &s, int patch = 0);
    const Surface &surface(int id) const { return surfaces_[(size_t)id]; }
    int surface_of(int tag) const { return tags_[(size_t)tag].surface; }
    const std::vector<Surface> &surfaces() const { return surfaces_; }

private:
    struct Entry { int surface, patch; };
    std::vector<Surface> surfaces_;
    std::vector<Entry>   tags_;
};

}  // namespace daicad

#endif

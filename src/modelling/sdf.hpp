// Signed distance shapes blended into one surface: how organic bodies are
// grown. Negative is inside.
#ifndef DAI_MODELLING_SDF_HPP
#define DAI_MODELLING_SDF_HPP

#include "hull.hpp"
#include "mesh.hpp"

#include <functional>
#include <memory>
#include <vector>

namespace daimodel {

enum class SdfKind { Sphere, Capsule, Ellipsoid, Box, Cylinder, Spindle, Hull };
enum class SdfOp { Union, Subtract, Intersect };

struct SdfNode {
    SdfKind kind = SdfKind::Sphere;
    SdfOp   op = SdfOp::Union;
    V3      a, b;                  /* centre | ends */
    V3      radii = v3(1, 1, 1);   /* ellipsoid radii | box half size */
    V3      rotate;                /* euler degrees, ellipsoid and box */
    double  ra = 1, rb = 1;        /* sphere, cylinder, spindle: radius | capsule: end radii | box: rounding */
    std::shared_ptr<const Hull> hull;
    double  smooth = 0;            /* blend distance in metres */
    bool    twin = false;          /* the same shape across x = 0 */
};

struct Field {
    std::vector<SdfNode>       nodes;
    std::function<double(V3)>  offset;            /* outward displacement, optional */
    double                     offset_reach = 0;  /* its largest magnitude          */
    double eval(V3 p) const;
    V3     gradient(V3 p) const;               /* normalised */
    void   bounds(V3 *lo, V3 *hi) const;       /* of the surface, padded by blends */
};

/* Meshes the zero surface on a grid of `cell` metres. The result is closed and
 * manifold by construction (marching tetrahedra), vertices sit on the surface
 * and normals come from the field. */
TriMesh polygonise(const Field &field, double cell);

} // namespace daimodel

#endif

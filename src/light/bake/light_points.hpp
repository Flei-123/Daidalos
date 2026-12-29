// The points light is computed at: every texel of the mapped objects, one per
// triangle of the others.
#ifndef DAI_LIGHT_POINTS_HPP
#define DAI_LIGHT_POINTS_HPP

#include "bake.hpp"

namespace dailight {

struct LightPoint {
    V3    position, normal;         /* the shading normal */
    V3    face;                     /* the triangle's own */
    float distance = 1e30f;         /* texels to the triangle that owns it, 0 = inside */
    bool  used() const { return distance < 1e29f; }
};

struct ObjectPoints {
    size_t   first = 0;                     /* in LightPoints::points */
    uint32_t width = 0, height = 0;         /* 0 = one point per triangle */
    uint32_t page = 0, x = 0, y = 0;        /* place in the light map */
    uint32_t charts = 0;                    /* index into LightPoints::charts */
    size_t   count() const { return (size_t)width * height; }
};

struct LightPoints {
    std::vector<LightPoint>   points;
    std::vector<ObjectPoints> objects;      /* one per BakeObject */
    std::vector<ChartedMesh>  charts;
    std::vector<BakeSkip>     skipped;
    uint32_t page_size = 0, pages = 0;
};

/* The object's transform. */
V3 to_world(const LitPart &at, V3 p);
V3 turn(const dai_quat &q, V3 v);

/* Unwraps, places and fills in. A mesh that cannot be unwrapped gets one point
 * per triangle and is listed in `skipped`. */
void build_points(const BakeScene &scene, LightPoints *out);

} // namespace dailight

#endif

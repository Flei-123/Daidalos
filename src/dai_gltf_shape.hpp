// The shape of the surface a primitive's UV square covers: a loader hands it to
// the renderer so that a picture shown on it later (a screen) is not stretched.
#ifndef DAI_GLTF_SHAPE_HPP
#define DAI_GLTF_SHAPE_HPP

#include "dai_render.h"

#include <cmath>

namespace daigltf {

// How far the surface runs for one unit of u and of v, in the mesh's space.
struct UvAxes {
    float u[3] = { 0, 0, 0 };
    float v[3] = { 0, 0, 0 };
};

// Area weighted over all triangles; exact for a flat rectangle, which is what a
// screen is. Triangles without UVs add nothing.
inline UvAxes uv_axes(const dai_vertex *vertices, const uint32_t *indices, size_t index_count) {
    UvAxes axes;
    for (size_t i = 0; i + 2 < index_count; i += 3) {
        const dai_vertex &a = vertices[indices[i]], &b = vertices[indices[i + 1]], &c = vertices[indices[i + 2]];
        const float du1 = b.u - a.u, dv1 = b.v - a.v, du2 = c.u - a.u, dv2 = c.v - a.v;
        const float det = du1 * dv2 - du2 * dv1;
        if (std::fabs(det) < 1e-9f) continue;
        const float e1[3] = { b.position.x - a.position.x, b.position.y - a.position.y, b.position.z - a.position.z };
        const float e2[3] = { c.position.x - a.position.x, c.position.y - a.position.y, c.position.z - a.position.z };
        const float weight = std::fabs(det) / det;      // the triangle's UV area cancels against 1 / det
        for (int k = 0; k < 3; ++k) {
            axes.u[k] += (e1[k] * dv2 - e2[k] * dv1) * weight;
            axes.v[k] += (e2[k] * du1 - e1[k] * du2) * weight;
        }
    }
    return axes;
}

// width / height once the piece stands in the model; `world` is column major.
inline float uv_aspect(const UvAxes &axes, const float world[16]) {
    float length[2];
    const float *both[2] = { axes.u, axes.v };
    for (int side = 0; side < 2; ++side) {
        float sum = 0;
        for (int row = 0; row < 3; ++row) {
            const float x = world[row] * both[side][0] + world[4 + row] * both[side][1] + world[8 + row] * both[side][2];
            sum += x * x;
        }
        length[side] = std::sqrt(sum);
    }
    return length[1] > 1e-9f ? length[0] / length[1] : 0.0f;
}

} // namespace daigltf

#endif

#include "solids.hpp"

#include "daidalos.h"

namespace daifigure {
namespace {

float clamped(float v, float limit) { return std::max(-limit, std::min(limit, v)); }

// Signed distance from a local point to the surface and the direction away from it.
struct Surface {
    float distance;
    dai_vec3 normal;
};

Surface around(dai_vec3 p, dai_vec3 core, float radius) {
    const dai_vec3 d = sub(p, core);
    return { length(d) - radius, unit(d, { 1, 0, 0 }) };
}

Surface box(dai_vec3 p, dai_vec3 h) {
    const dai_vec3 q{ clamped(p.x, h.x), clamped(p.y, h.y), clamped(p.z, h.z) };
    const dai_vec3 d = sub(p, q);
    const float out = length(d);
    if (out > 1e-6f) return { out, scaled(d, 1 / out) };
    const float x = h.x - std::fabs(p.x), y = h.y - std::fabs(p.y), z = h.z - std::fabs(p.z);
    if (x <= y && x <= z) return { -x, { p.x < 0 ? -1.f : 1.f, 0, 0 } };
    if (y <= z) return { -y, { 0, p.y < 0 ? -1.f : 1.f, 0 } };
    return { -z, { 0, 0, p.z < 0 ? -1.f : 1.f } };
}

Surface cylinder(dai_vec3 p, float radius, float half) {
    const float rho = std::sqrt(p.x * p.x + p.z * p.z);
    const dai_vec3 radial = unit({ p.x, 0, p.z }, { 1, 0, 0 });
    if (rho > radius || std::fabs(p.y) > half) {
        const dai_vec3 rim = scaled(radial, std::min(rho, radius));
        const dai_vec3 d = sub(p, { rim.x, clamped(p.y, half), rim.z });
        const float out = length(d);
        return { out, unit(d, radial) };
    }
    if (radius - rho <= half - std::fabs(p.y)) return { rho - radius, radial };
    return { std::fabs(p.y) - half, { 0, p.y < 0 ? -1.f : 1.f, 0 } };
}

Surface surface_of(const Solid &s, dai_vec3 p) {
    switch (s.shape) {
    case DAI_SHAPE_SPHERE:   return around(p, { 0, 0, 0 }, s.half.x);
    case DAI_SHAPE_CAPSULE:  return around(p, { 0, clamped(p.y, s.half.y), 0 }, s.half.x);
    case DAI_SHAPE_CYLINDER: return cylinder(p, s.half.x, s.half.y);
    default:                 return box(p, s.half);
    }
}

}  // namespace

float depth_in(const Solid &solid, dai_vec3 centre, float radius, dai_vec3 *out) {
    const dai_vec3 apart = sub(centre, solid.position);
    const float reach = solid.bound() + radius;
    if (dot(apart, apart) > reach * reach) return 0;
    const dai_vec3 local = daimath::rotate(daimath::conjugate(solid.rotation), apart);
    const Surface s = surface_of(solid, local);
    *out = daimath::rotate(solid.rotation, s.normal);
    return radius - s.distance;
}

}  // namespace daifigure

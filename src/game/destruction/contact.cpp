#include "contact.hpp"

#include "dai_vecmath.hpp"

#include <cmath>

using namespace daimath;

namespace daidestruct {
namespace {

void axes(const Piece &p, dai_vec3 out[3]) {
    out[0] = rotate(p.turn, { 1, 0, 0 });
    out[1] = rotate(p.turn, { 0, 1, 0 });
    out[2] = rotate(p.turn, { 0, 0, 1 });
}

float extent_along(const Piece &p, const dai_vec3 own[3], dai_vec3 axis) {
    return std::fabs(dot(own[0], axis)) * p.half.x + std::fabs(dot(own[1], axis)) * p.half.y
         + std::fabs(dot(own[2], axis)) * p.half.z;
}

}  // namespace

dai_vec3 world_reach(const Piece &p) {
    dai_vec3 own[3];
    axes(p, own);
    return { extent_along(p, own, { 1, 0, 0 }), extent_along(p, own, { 0, 1, 0 }),
             extent_along(p, own, { 0, 0, 1 }) };
}

bool touching(const Piece &a, const Piece &b, float margin) {
    dai_vec3 of_a[3], of_b[3], tries[15];
    axes(a, of_a);
    axes(b, of_b);
    int count = 0;
    for (int i = 0; i < 3; ++i) tries[count++] = of_a[i];
    for (int i = 0; i < 3; ++i) tries[count++] = of_b[i];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) tries[count++] = cross(of_a[i], of_b[j]);

    const dai_vec3 between = difference(b.center, a.center);
    for (const dai_vec3 &raw : tries) {
        if (dot(raw, raw) < 1e-6f) continue;   // parallel edges give no axis
        const dai_vec3 axis = unit(raw);
        if (std::fabs(dot(between, axis)) > extent_along(a, of_a, axis) + extent_along(b, of_b, axis) + margin)
            return false;
    }
    return true;
}

}  // namespace daidestruct

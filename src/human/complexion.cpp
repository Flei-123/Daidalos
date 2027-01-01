#include "complexion.hpp"

#include "raster.hpp"

#include <cmath>
#include <cstring>

namespace daihuman {
namespace {

// Places measured from the middle between the eyes, in eye distances; both sides
// of the face where `aside` is not 0.
struct Spot {
    double aside, up, ahead, radius;
    double red, green, blue;        // factors at the middle of the spot
};

const double STRENGTH = 0.55;      // of the table: more reads as a cold or a sunburn

const Spot SPOTS[] = {
    { 0.00, -0.68, 0.50, 0.30, 1.07, 0.89, 0.88 },   // tip of the nose
    { 0.68, -0.60, 0.05, 0.50, 1.06, 0.90, 0.90 },   // cheeks
    { 1.18, -0.30, -1.25, 0.42, 1.08, 0.87, 0.85 },  // ears
    { 0.00, -1.70, 0.25, 0.40, 1.04, 0.93, 0.92 },   // chin
    { 0.50, -0.20, 0.08, 0.24, 0.90, 0.86, 0.90 },   // under the eyes
    { 0.50, 0.14, 0.10, 0.22, 0.93, 0.89, 0.89 },    // lids
    { 0.00, 0.85, 0.05, 0.85, 1.01, 1.01, 0.95 },    // forehead, over the bone
};

const daimodel::Joint *joint_named(const daimodel::Skeleton &skeleton, const char *name) {
    for (const daimodel::Joint &j : skeleton.joints)
        if (j.name == name) return &j;
    return nullptr;
}

} // namespace

void flush_face(const ObjMesh &body, const daimodel::Skeleton &skeleton, Bitmap *skin) {
    const daimodel::Joint *left = joint_named(skeleton, "eye_l"), *right = joint_named(skeleton, "eye_r");
    if (!left || !right) return;
    const V3 middle = daimodel::mul(daimodel::add(left->pos, right->pos), 0.5);
    const double apart = std::fabs(left->pos.x - right->pos.x);
    if (apart <= 0) return;
    std::vector<double> factor[3];
    for (std::vector<double> &channel : factor) channel.assign(body.points.size(), 1.0);
    for (size_t i = 0; i < body.points.size(); ++i) {
        const V3 at = daimodel::mul(daimodel::sub(body.points[i], middle), 1 / apart);
        if (std::fabs(at.x) > 3 || std::fabs(at.y) > 3) continue;
        for (const Spot &s : SPOTS) {
            const double dx = std::fabs(at.x) - s.aside, dy = at.y - s.up, dz = at.z - s.ahead;
            const double weight = STRENGTH * std::exp(-(dx * dx + dy * dy + dz * dz) / (s.radius * s.radius));
            factor[0][i] *= 1 + (s.red - 1) * weight;
            factor[1][i] *= 1 + (s.green - 1) * weight;
            factor[2][i] *= 1 + (s.blue - 1) * weight;
        }
    }
    for (int c = 0; c < 3; ++c)
        each_pixel(body, factor[c], skin, [c](int, double times, uint8_t *p) {
            if (times != 1.0) p[c] = to_byte(p[c] * times);
        });
}

} // namespace daihuman

#include "skull.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

using namespace daimodel;

namespace {

const double FAR = 0.25;           /* metres, outside of every head */
const double EAR = 0.03;           /* what stands off further than an ear is a horn or an elf's */
const double MIDDLE = 0.3;         /* of the way from the eyes to the crown */

double eye_height(const Body &body) {
    double sum = 0, count = 0;
    for (const Quad &q : body.pack->groups.at("helper-l-eye")) for (uint16_t p : q.v) { sum += body.points[p].y; count += 1; }
    return sum / count;
}

} // namespace

V3 direction(Bearing b) {
    return v3(std::sin(b.around) * std::cos(b.up), std::sin(b.up), std::cos(b.around) * std::cos(b.up));
}

Bearing bearing_of(V3 d) {
    return { std::atan2(d.x, d.z), std::asin(std::max(-1.0, std::min(1.0, d.y))) };
}

Skull::Skull(const Body &body) : mesh_(solid(sheet_of(body, "body"))), surface_(mesh_), eyes_(eye_height(body)) {
    for (const Quad &q : body.pack->groups.at("body")) for (uint16_t p : q.v) if (body.points[p].y > body.points[top_].y) top_ = p;
    crown_ = body.points[top_].y;
    middle_ = v3(0, eyes_ + MIDDLE * (crown_ - eyes_), body.points[top_].z);
    middle_.z += 0.5 * (skin(v3(0, 0, 1)) - skin(v3(0, 0, -1)));
}

double Skull::skin(V3 direction) const {
    Hit hit;
    return surface_.ray(middle_, direction, FAR, &hit) ? hit.t : 0;
}

double Skull::with_ears(V3 direction) const {
    Hit hit;
    const double inner = skin(direction);
    if (!surface_.ray(add(middle_, mul(direction, FAR)), mul(direction, -1), FAR, &hit)) return inner;
    return std::min(FAR - hit.t, inner + EAR);
}

} // namespace daihuman

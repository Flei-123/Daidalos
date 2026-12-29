#include "body.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

namespace {

void pull(const Shape &shape, double amount, std::vector<V3> *points) {
    for (size_t i = 0; i < shape.vertex.size(); ++i) {
        V3 &p = (*points)[shape.vertex[i]];
        p = daimodel::add(p, daimodel::mul(shape.at(i), amount));
    }
}

double tall(const Pack &pack, const std::vector<V3> &points) {
    double lo = 1e9, hi = -1e9;
    for (const Quad &q : pack.groups.at("body"))
        for (uint16_t v : q.v) { lo = std::min(lo, points[v].y); hi = std::max(hi, points[v].y); }
    return hi - lo;
}

/* From the hinge of the jaw to the crown. */
double head_size(const Pack &pack, const std::vector<V3> &points) {
    const auto place = [&](const char *cube) { return points[pack.groups.at(cube).front().v[0]]; };
    return daimodel::length(daimodel::sub(place("joint-head-2"), place("joint-mouth")));
}

/* The shapes for tall and small people move legs and arms, not only the size. They
 * are measured once; what they cannot reach is left to plain scaling. */
void reach_height(const Pack &pack, const Person &person, std::vector<V3> *points) {
    const double wanted = person.build.height, now = tall(pack, *points);
    if (wanted <= 0) return;
    const std::vector<Pull> way = height_pulls(pack, person.build, wanted > now);
    std::vector<V3> end = *points;
    for (const Pull &p : way) pull(*p.shape, p.amount, &end);
    const double gain = tall(pack, end) - now;
    const double amount = std::fabs(gain) > 1e-6 ? std::max(0.0, std::min(1.0, (wanted - now) / gain)) : 0;
    for (const Pull &p : way) pull(*p.shape, p.amount * amount, points);
    const double scale = wanted / tall(pack, *points);
    for (V3 &p : *points) p = daimodel::mul(p, scale);
}

} // namespace

bool make_body(const Pack &pack, const Person &person, Body *out, std::string *err) {
    if (!pack.groups.count("body")) return daimodel::fail(err, "human: the body data has no body");
    out->pack = &pack;
    out->points = pack.points;
    for (const Pull &p : pulls_of(pack, person)) pull(*p.shape, p.amount, &out->points);
    reach_height(pack, person, &out->points);
    out->height = tall(pack, out->points);
    if (!make_rig(pack, out->points, &out->rig, err)) return false;
    out->head_scale = head_size(pack, out->points) / head_size(pack, pack.points);
    return true;
}

} // namespace daihuman

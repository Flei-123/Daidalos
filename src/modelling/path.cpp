#include "path.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kHandOver = 0.3;   /* fraction of a segment shared with its neighbour */

V3 catmull_rom(V3 p0, V3 p1, V3 p2, V3 p3, double t) {
    const double t2 = t * t, t3 = t2 * t;
    V3 r = mul(p1, 2.0);
    r = add(r, mul(sub(p2, p0), t));
    r = add(r, mul(add(sub(mul(p0, 2.0), mul(p1, 5.0)), sub(mul(p2, 4.0), p3)), t2));
    r = add(r, mul(add(sub(mul(p1, 3.0), p0), sub(p3, mul(p2, 3.0))), t3));
    return mul(r, 0.5);
}

} // namespace

double Path::length() const {
    double total = 0;
    for (size_t i = 1; i < points.size(); ++i) total += daiblock::length(sub(points[i], points[i - 1]));
    return total;
}

void Path::locate(double u, size_t *segment, double *t) const {
    const double want = std::max(0.0, std::min(1.0, u)) * length();
    double done = 0;
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        const double l = daiblock::length(sub(points[i + 1], points[i]));
        if (done + l >= want || i + 2 == points.size()) {
            *segment = i;
            *t = l > 0 ? std::min(1.0, (want - done) / l) : 0;
            return;
        }
        done += l;
    }
    *segment = 0;
    *t = 0;
}

V3 Path::position(double u) const {
    if (points.size() < 2) return points.empty() ? v3(0, 0, 0) : points[0];
    size_t s;
    double t;
    locate(u, &s, &t);
    if (!smooth) return lerp(points[s], points[s + 1], t);
    const size_t last = points.size() - 1;
    const size_t before = s ? s - 1 : closed ? last - 1 : 0, after = s + 2 <= last ? s + 2 : closed ? 1 : last;
    return catmull_rom(points[before], points[s], points[s + 1], points[after], t);
}

V3 Path::tangent(double u) const {
    const double e = 1e-3;
    const double next = u + e <= 1 ? u + e : closed ? u + e - 1 : 1, last = u - e >= 0 ? u - e : closed ? u - e + 1 : 0;
    const V3 d = sub(position(next), position(last));
    return normalise(d);
}

Weights Path::weights(double u) const {
    if (points.size() < 2) return Weights{};
    size_t s;
    double t;
    locate(u, &s, &t);
    int joint[3] = { joints[s], -1, -1 };
    double w[3] = { 1, 0, 0 };
    if (t < kHandOver && s > 0) {
        joint[1] = joints[s - 1];
        w[1] = 0.5 * (1 - t / kHandOver);
        w[0] = 1 - w[1];
    } else if (t > 1 - kHandOver && s + 2 < points.size()) {
        joint[2] = joints[s + 1];
        w[2] = 0.5 * (t - (1 - kHandOver)) / kHandOver;
        w[0] = 1 - w[2];
    }
    return pick_weights(joint, w, 3);
}

Weights pick_weights(const int *joints, const double *weights, size_t count) {
    std::vector<std::pair<double, int>> list;
    for (size_t i = 0; i < count; ++i) {
        if (joints[i] < 0 || weights[i] <= 0) continue;
        bool merged = false;
        for (auto &e : list)
            if (e.second == joints[i]) { e.first += weights[i]; merged = true; }
        if (!merged) list.emplace_back(weights[i], joints[i]);
    }
    std::stable_sort(list.begin(), list.end(),
                     [](const std::pair<double, int> &a, const std::pair<double, int> &b) {
                         return a.first > b.first;
                     });
    if (list.size() > 4) list.resize(4);
    double sum = 0;
    for (const auto &e : list) sum += e.first;
    Weights out;
    for (size_t i = 0; i < list.size(); ++i) {
        out.joint[i] = static_cast<uint8_t>(list[i].second);
        out.weight[i] = static_cast<float>(list[i].first / sum);
    }
    return out;
}

Weights blend_weights(const Weights &a, const Weights &b, double t) {
    int joint[8];
    double w[8];
    for (int i = 0; i < 4; ++i) {
        joint[i] = a.joint[i];
        w[i] = a.weight[i] * (1 - t);
        joint[i + 4] = b.joint[i];
        w[i + 4] = b.weight[i] * t;
    }
    return pick_weights(joint, w, 8);
}

bool read_point(const Json *v, const Skeleton &skeleton, V3 *pos, int *joint, std::string *err) {
    *joint = -1;
    const bool list = v && v->type == Json::ARRAY;
    if (list && v->size() == 3 && v->at(0)->type == Json::NUMBER) {
        *pos = vector3(v, *pos);
        return true;
    }
    const Json *name = list && v->size() == 4 ? v->at(0) : v;
    if (!name || name->type != Json::STRING) return fail(err, "a point is [x,y,z], a joint name or [joint, x,y,z]");
    *joint = skeleton.find(name->str);
    if (*joint < 0) return fail(err, "a point names the unknown joint " + name->str);
    *pos = skeleton.joints[*joint].pos;
    if (list) *pos = add(*pos, v3(v->at(1)->num(), v->at(2)->num(), v->at(3)->num()));
    return true;
}

/* "arm*": every joint of the chain arm0, arm1, ... */
static bool add_chain(const Json &entry, const Skeleton &skeleton, Path &out) {
    if (entry.type != Json::STRING || entry.str.size() < 2 || entry.str.back() != '*') return false;
    const std::string prefix = entry.str.substr(0, entry.str.size() - 1);
    int found = 0;
    for (int joint; (joint = skeleton.find(prefix + std::to_string(found))) >= 0; ++found) {
        out.points.push_back(skeleton.joints[joint].pos);
        out.joints.push_back(joint);
    }
    return found > 0;
}

bool read_path(const Json *list, const Skeleton &skeleton, Path &out, std::string *err) {
    if (!list || list->type != Json::ARRAY || !list->size())
        return fail(err, "a path needs at least two points or joint names");
    for (size_t i = 0; i < list->size(); ++i) {
        if (add_chain(*list->at(i), skeleton, out)) continue;
        V3 pos = v3(0, 0, 0);
        int joint;
        if (!read_point(list->at(i), skeleton, &pos, &joint, err)) return false;
        out.points.push_back(pos);
        out.joints.push_back(joint);
    }
    if (out.points.size() < 2) return fail(err, "a path needs at least two points or joint names");
    return true;
}

} // namespace daimodel

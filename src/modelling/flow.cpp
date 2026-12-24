#include "flow.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const int    kKnotsPerPiece = 8;
const double kLeast = 0.08;          /* a chain with a smaller share is left out */

double radius_at(const Path &path, const Skeleton &skeleton, double u) {
    double done = 0, total = path.length(), radius = 0.1;
    for (size_t i = 0; i < path.points.size(); ++i) {
        if (i) done += length(sub(path.points[i], path.points[i - 1]));
        if (path.joints[i] < 0) continue;
        const double here = skeleton.joints[path.joints[i]].radius;
        if (done >= u * total) return here;
        radius = here;
    }
    return radius;
}

Path twin_of(const Path &path, const Skeleton &skeleton, bool *sided) {
    Path twin = path;
    *sided = false;
    for (size_t i = 0; i < path.points.size(); ++i) {
        twin.points[i].x = -twin.points[i].x;
        if (path.joints[i] < 0) continue;
        const std::string &name = skeleton.joints[path.joints[i]].name, other = mirrored_name(name);
        *sided = *sided || other != name;
        twin.joints[i] = std::max(0, skeleton.find(other));
    }
    return twin;
}

} // namespace

Flow::Chain Flow::chain_of(const Path &path, const Skeleton &skeleton) {
    const int count = kKnotsPerPiece * int(path.points.size() - 1);
    Chain chain(count + 1);
    for (int i = 0; i <= count; ++i) {
        Knot &k = chain[i];
        const double u = double(i) / count;
        k.pos = path.position(u);
        k.forward = path.tangent(u);
        k.radius = std::max(0.01, radius_at(path, skeleton, u));
        /* carried along from knot to knot, so the pattern never spins */
        V3 side = i ? chain[i - 1].side : cross(std::fabs(k.forward.y) > 0.95 ? v3(0, 0, 1) : v3(0, 1, 0), k.forward);
        k.side = normalise(sub(side, mul(k.forward, dot(side, k.forward))));
        k.lift = cross(k.forward, k.side);
        if (i) k.at = chain[i - 1].at + length(sub(k.pos, chain[i - 1].pos));
    }
    return chain;
}

bool Flow::read(const Json &paths, const Skeleton &skeleton, Flow &out, std::string *err) {
    for (size_t i = 0; i < paths.size(); ++i) {
        Path path;
        if (!read_path(paths.at(i), skeleton, path, err)) return false;
        path.smooth = true;
        out.chains_.push_back(chain_of(path, skeleton));
        bool sided;
        const Path twin = twin_of(path, skeleton, &sided);
        if (sided) out.chains_.push_back(chain_of(twin, skeleton));
    }
    return !out.chains_.empty() || fail(err, "\"along\" is an axis or a list of paths");
}

Flow::Place Flow::nearest(const Chain &chain, V3 p) {
    Place best;
    for (size_t i = 0; i + 1 < chain.size(); ++i) {
        const V3 ab = sub(chain[i + 1].pos, chain[i].pos), ap = sub(p, chain[i].pos);
        const double l2 = std::max(dot(ab, ab), 1e-12);
        double t = dot(ap, ab) / l2;
        /* beyond both ends the chain runs on straight */
        if (i > 0) t = std::max(0.0, t);
        if (i + 2 < chain.size()) t = std::min(1.0, t);
        const double d = length(sub(ap, mul(ab, std::max(0.0, std::min(1.0, t)))));
        if (d < best.distance) best = { i, t, d };
    }
    return best;
}

Flow::Straight Flow::straight(const Chain &chain, const Place &place, V3 p, V3 normal) {
    const Knot &a = chain[place.knot], &b = chain[place.knot + 1];
    const V3 centre = lerp(a.pos, b.pos, place.t);
    const double t = std::max(0.0, std::min(1.0, place.t));
    const V3 side = normalise(lerp(a.side, b.side, t)), lift = normalise(lerp(a.lift, b.lift, t));
    const V3 forward = cross(side, lift), out = sub(p, centre);
    Straight s;
    s.p = v3(dot(out, side), dot(out, lift), a.at + (b.at - a.at) * place.t);
    s.normal = v3(dot(normal, side), dot(normal, lift), dot(normal, forward));
    return s;
}

int Flow::straighten(V3 p, V3 normal, Straight out[kMost]) const {
    int count = 0;
    for (const Chain &chain : chains_) {
        const Place place = nearest(chain, p);
        const double t = std::max(0.0, std::min(1.0, place.t));
        const double radius = chain[place.knot].radius * (1 - t) + chain[place.knot + 1].radius * t;
        const double d = place.distance / radius, d2 = d * d + 0.05;
        const double weight = 1 / (d2 * d2 * d2);     /* as the skin does: a thin limb leaves the trunk alone */
        int at = count < kMost ? count++ : kMost;
        while (at > 0 && out[at - 1].weight < weight) {
            if (at < kMost) out[at] = out[at - 1];
            --at;
        }
        if (at == kMost) continue;
        out[at] = straight(chain, place, p, normal);
        out[at].weight = weight;
    }
    /* A small share fades to nothing instead of stopping with a jump. */
    double share = count == kMost ? out[1].weight / (out[0].weight + out[1].weight) : 0;
    share = std::max(0.0, (share - kLeast) / (1 - 2 * kLeast));
    out[0].weight = 1 - share;
    out[1].weight = share;
    return share > 0 ? kMost : 1;
}

} // namespace daimodel

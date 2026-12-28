#include "form.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace daimodel {

namespace {

const double kProbe = 0.006;         /* metres the probe stands off the surface: finer steps are not corners */
const double kOtherFace = 0.7;       /* cosine: what is flatter than this counts as the same face  */
const double kFootShare = 0.25;      /* of the height: a floor is not all foot */
const double kBackFace = -0.5;       /* and beyond this as the far side of a sheet */

uint32_t root_of(std::vector<uint32_t> &parent, uint32_t i) {
    while (parent[i] != i) i = parent[i] = parent[parent[i]];
    return i;
}

std::vector<uint32_t> bodies_of(const TriMesh &m) {
    const std::vector<uint32_t> points = point_ids(m);
    std::vector<uint32_t> parent(m.pos.size());
    std::iota(parent.begin(), parent.end(), 0u);
    for (size_t i = 0; i < m.idx.size(); i += 3)
        for (size_t k = 1; k < 3; ++k)
            parent[root_of(parent, points[m.idx[i + k]])] = root_of(parent, points[m.idx[i]]);
    std::vector<uint32_t> body(m.triangle_count());
    for (size_t t = 0; t < body.size(); ++t) body[t] = root_of(parent, points[m.idx[t * 3]]);
    return body;
}

V3 normal_of(const TriMesh &m, const Hit &h) {
    const uint32_t *tri = &m.idx[h.triangle * 3];
    return normalise(add(mul(m.nrm[tri[0]], 1 - h.u - h.v), add(mul(m.nrm[tri[1]], h.u), mul(m.nrm[tri[2]], h.v))));
}

} // namespace

Form::Form(const TriMesh &mesh) : tree_(mesh), body_(bodies_of(mesh)) {
    V3 hi, lo;
    bounds(mesh, &lo, &hi);
    lowest_ = lo.y;
    foot_ = kFootShare * (hi.y - lo.y);
}

bool Form::surface(V3 p, double reach, V3 *point, V3 *normal) const {
    Hit h;
    if (!tree_.closest(p, reach, &h)) return false;
    *point = h.point;
    *normal = normal_of(tree_.mesh(), h);
    return true;
}

Place Form::at(V3 p, V3 normal) const {
    Place place;
    place.form = this;
    if (p.y - lowest_ < foot_) place.foot = p.y - lowest_;
    Hit own, hit;
    if (!tree_.closest(p, kReach, &own)) return place;
    const uint32_t body = body_[own.triangle];
    if (tree_.closest(p, kReach, [&](const Hit &h) { return body_[h.triangle] != body; }, &hit)) place.joint = hit.t;

    /* Another face of the same body: a corner folds away from a probe below the surface, or
     * towards one above it. */
    const auto other_face = [&](V3 probe, double side) {
        return tree_.closest(probe, kReach, [&, probe, side](const Hit &h) {
            if (body_[h.triangle] != body) return false;
            const V3 face = normalise(face_normal(tree_.mesh(), h.triangle));
            const double turned = dot(face, normal);
            return turned < kOtherFace && turned > kBackFace && dot(face, sub(probe, h.point)) * side > 0;
        }, &hit);
    };
    if (other_face(sub(p, mul(normal, kProbe)), -1)) place.edge = hit.t;
    if (other_face(add(p, mul(normal, kProbe)), 1)) place.joint = std::min(place.joint, hit.t);
    return place;
}

void Form::prepare(const RunStyle &style) {
    if (runs_.count(style)) return;
    if (!searched_) springs_ = find_springs(*this);
    searched_ = true;
    runs_.emplace(style, Runs(*this, springs_, style));
}

double Form::run(const RunStyle &style, V3 p, V3 normal) const {
    const auto found = runs_.find(style);
    return found == runs_.end() ? 0 : found->second.strength(p, normal);
}

} // namespace daimodel

#include "solids.hpp"

#include <algorithm>
#include <cmath>

namespace daicheck {

using daimodel::add;
using daimodel::cross;
using daimodel::dot;
using daimodel::length;
using daimodel::mul;
using daimodel::sub;
using daiblock::v3;

namespace {

const double SAMPLE_SPACING = 0.04;
const int MAX_SAMPLES = 1200;
const int MAX_CROSSINGS = 64;

}  // namespace

void Bounds::take(const V3 &p) {
    lo = v3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
    hi = v3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
}

void Bounds::take(const Bounds &o) { take(o.lo); take(o.hi); }

bool Bounds::meets(const Bounds &o, double m) const {
    return lo.x <= o.hi.x + m && o.lo.x <= hi.x + m && lo.y <= o.hi.y + m && o.lo.y <= hi.y + m &&
           lo.z <= o.hi.z + m && o.lo.z <= hi.z + m;
}

V3 triangle_normal(const TriMesh &m, size_t t) {
    const V3 &a = m.pos[m.idx[t * 3]];
    return daimodel::normalise(cross(sub(m.pos[m.idx[t * 3 + 1]], a), sub(m.pos[m.idx[t * 3 + 2]], a)));
}

Solid::Solid(TriMesh mesh, std::string material) : mesh_(std::move(mesh)), material_(std::move(material)) {
    for (const V3 &p : mesh_.pos) bounds_.take(p);
    for (size_t t = 0; t < mesh_.triangle_count(); ++t) {
        const V3 &a = mesh_.pos[mesh_.idx[t * 3]];
        area_ += 0.5 * length(cross(sub(mesh_.pos[mesh_.idx[t * 3 + 1]], a), sub(mesh_.pos[mesh_.idx[t * 3 + 2]], a)));
    }
}

const daimodel::Bvh &Solid::bvh() const {
    if (!bvh_) bvh_.reset(new daimodel::Bvh(mesh_));
    return *bvh_;
}

// Evenly by area: a triangle gets a sample whenever the running area passes the
// next step, at a place that wanders over the triangle.
const std::vector<Sample> &Solid::samples() const {
    if (!samples_.empty() || area_ <= 0) return samples_;
    const double step = std::max(SAMPLE_SPACING * SAMPLE_SPACING, area_ / MAX_SAMPLES);
    double due = step * 0.5, seen = 0;
    int n = 0;
    for (size_t t = 0; t < mesh_.triangle_count(); ++t) {
        const V3 a = mesh_.pos[mesh_.idx[t * 3]], b = mesh_.pos[mesh_.idx[t * 3 + 1]], c = mesh_.pos[mesh_.idx[t * 3 + 2]];
        seen += 0.5 * length(cross(sub(b, a), sub(c, a)));
        for (; due <= seen; due += step, ++n) {
            double u = std::fmod(0.5 + n * 0.7548776662, 1.0), v = std::fmod(0.5 + n * 0.5698402910, 1.0);
            if (u + v > 1) { u = 1 - u; v = 1 - v; }
            samples_.push_back({ add(a, add(mul(sub(b, a), u), mul(sub(c, a), v))), triangle_normal(mesh_, t), step });
        }
    }
    return samples_;
}

bool Solid::inside(V3 p) const {
    if (p.x < bounds_.lo.x || p.x > bounds_.hi.x || p.y < bounds_.lo.y || p.y > bounds_.hi.y ||
        p.z < bounds_.lo.z || p.z > bounds_.hi.z) return false;
    return daimodel::inside_mesh(bvh(), p);
}

double Solid::distance(V3 p, double limit) const {
    daimodel::Hit hit;
    return bvh().closest(p, limit, &hit) ? hit.t : limit;
}

V3 Solid::nearest_normal(V3 p) const {
    daimodel::Hit hit;
    return bvh().closest(p, 1e4, &hit) ? triangle_normal(mesh_, hit.triangle) : v3(0, 1, 0);
}

double Solid::way_out(V3 p, V3 dir, double limit) const {
    double gone = 0;
    daimodel::Hit hit;
    for (int i = 0; i < MAX_CROSSINGS && bvh().ray(add(p, mul(dir, gone + 1e-5)), dir, limit - gone, &hit); ++i)
        gone += hit.t + 1e-5;
    return gone;
}

std::vector<std::unique_ptr<Solid>> solids_of(const std::vector<daimodel::NamedMesh> &parts) {
    std::vector<std::unique_ptr<Solid>> out;
    for (daimodel::NamedMesh &body : daimodel::split_bodies(parts))
        out.emplace_back(new Solid(std::move(body.mesh), std::move(body.name)));
    return out;
}

}  // namespace daicheck

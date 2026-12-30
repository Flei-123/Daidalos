#include "autorig.hpp"

#include "glb_skin.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace daimotion {
namespace autorig {

namespace {

using daimodel::TriMesh;
using daimodel::V3;

const double kWeld = 1e-4;          /* metres: seams of texture and material split vertices */
const double kFittingHeight = 1.7;  /* metres the body is brought to while it is fitted */

V3 turned(const V3 &p, double deg) {
    const double a = deg * 3.14159265358979323846 / 180;
    return daiblock::v3(p.x * std::cos(a) + p.z * std::sin(a), p.y, p.z * std::cos(a) - p.x * std::sin(a));
}

/* From the file into the fitting frame: looking along +Z, kFittingHeight tall,
 * so that no tolerance depends on the units the author worked in. */
struct Frame {
    double yaw = 0, scale = 1;

    V3 in(const V3 &p) const { return daiblock::mul(turned(p, -yaw), scale); }
    V3 out(const V3 &p) const { return turned(daiblock::mul(p, 1 / scale), yaw); }
};

/* All parts as one surface in file space, only good for reading its shape. */
TriMesh joined(const std::vector<Part> &parts) {
    TriMesh m;
    for (const Part &part : parts) {
        const uint32_t first = static_cast<uint32_t>(m.pos.size());
        m.pos.insert(m.pos.end(), part.pos.begin(), part.pos.end());
        for (uint32_t i : part.indices) m.idx.push_back(first + i);
    }
    return m;
}

/* All parts as one welded surface: clothes and body then share their weights.
 * `vertex_of` maps every part vertex to its welded one. */
TriMesh welded(const std::vector<Part> &parts, const Frame &frame, std::vector<uint32_t> &vertex_of) {
    TriMesh m;
    std::map<std::array<long long, 3>, uint32_t> seen;
    for (const Part &part : parts) {
        const size_t first = vertex_of.size();
        for (const V3 &p : part.pos) {
            const V3 q = frame.in(p);
            const std::array<long long, 3> key{ std::llround(q.x / kWeld), std::llround(q.y / kWeld),
                                                std::llround(q.z / kWeld) };
            const auto found = seen.emplace(key, static_cast<uint32_t>(m.pos.size()));
            if (found.second) m.pos.push_back(q);
            vertex_of.push_back(found.first->second);
        }
        for (uint32_t i : part.indices) m.idx.push_back(vertex_of[first + i]);
    }
    return m;
}

bool height_of(const TriMesh &m, double *height) {
    double low = 1e30, high = -1e30;
    for (const V3 &p : m.pos) {
        low = std::min<double>(low, p.y);
        high = std::max<double>(high, p.y);
    }
    *height = high - low;
    return high > low;
}

} // namespace

bool rig_glb(const std::string &in, const std::string &out, const Options &options, Rigged &report, std::string *err) {
    glbfile::File f;
    if (!glbfile::open(in, f)) { *err = in + " is not a readable .glb"; return false; }
    std::vector<Part> parts;
    if (!read_parts(f, parts, err)) return false;
    const TriMesh shape = joined(parts);
    double height = 0;
    if (!height_of(shape, &height)) { *err = "the model has no height"; return false; }
    const Stance stance = stance_of(shape);
    report.kind = options.kind != Kind::AUTO ? options.kind : stance.kind;
    report.yaw_deg = options.yaw_given ? options.yaw_deg : stance.yaw_deg;
    const Frame frame{ report.yaw_deg, kFittingHeight / height };
    std::vector<uint32_t> vertex_of;
    TriMesh body = welded(parts, frame, vertex_of);
    const bool fitted = report.kind == Kind::QUADRUPED ? fit_quadruped(body, report.skeleton, err)
                                                       : fit_biped(body, report.skeleton, err);
    if (!fitted) return false;
    weigh(body, report.skeleton);
    std::vector<daimodel::Weights> skin;
    for (uint32_t v : vertex_of) skin.push_back(body.skin[v]);
    report.vertices = skin.size();
    for (daimodel::Joint &j : report.skeleton.joints) {
        j.pos = frame.out(j.pos);
        j.radius /= frame.scale;
    }
    return write_skinned(f, parts, report.skeleton, skin, out, err);
}

} // namespace autorig
} // namespace daimotion

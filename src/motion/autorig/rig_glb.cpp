#include "autorig.hpp"

#include "glb_skin.hpp"

#include <array>
#include <cmath>
#include <map>

namespace daimotion {
namespace autorig {

namespace {

using daimodel::TriMesh;
using daimodel::V3;

const double kWeld = 1e-4;   /* metres: seams of texture and material split vertices */

V3 turned(const V3 &p, double deg) {
    const double a = deg * 3.14159265358979323846 / 180;
    return daiblock::v3(p.x * std::cos(a) + p.z * std::sin(a), p.y, p.z * std::cos(a) - p.x * std::sin(a));
}

/* All parts as one welded surface: clothes and body then share their weights.
 * `vertex_of` maps every part vertex to its welded one. */
TriMesh welded(const std::vector<Part> &parts, double yaw, std::vector<uint32_t> &vertex_of) {
    TriMesh m;
    std::map<std::array<long long, 3>, uint32_t> seen;
    for (const Part &part : parts) {
        const size_t first = vertex_of.size();
        for (const V3 &p : part.pos) {
            const V3 q = turned(p, -yaw);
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

} // namespace

bool rig_glb(const std::string &in, const std::string &out, const Options &options, Rigged &report, std::string *err) {
    glbfile::File f;
    if (!glbfile::open(in, f)) { *err = in + " is not a readable .glb"; return false; }
    std::vector<Part> parts;
    if (!read_parts(f, parts, err)) return false;
    std::vector<uint32_t> vertex_of;
    TriMesh body = welded(parts, options.yaw_deg, vertex_of);
    report.kind = options.kind != Kind::AUTO ? options.kind : looks_quadruped(body) ? Kind::QUADRUPED : Kind::BIPED;
    const bool fitted = report.kind == Kind::QUADRUPED ? fit_quadruped(body, report.skeleton, err)
                                                       : fit_biped(body, report.skeleton, err);
    if (!fitted) return false;
    weigh(body, report.skeleton);
    std::vector<daimodel::Weights> skin;
    for (uint32_t v : vertex_of) skin.push_back(body.skin[v]);
    report.vertices = skin.size();
    for (daimodel::Joint &j : report.skeleton.joints) j.pos = turned(j.pos, options.yaw_deg);
    return write_skinned(f, parts, report.skeleton, skin, out, err);
}

} // namespace autorig
} // namespace daimotion

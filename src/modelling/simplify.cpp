#include "simplify.hpp"

#include "meshoptimizer.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace daimodel {

namespace {

const float kNormalWeight = 0.5f;
const float kUvWeight = 1.0f;
const float kAnyError = 1.0f;      /* relative to the mesh: reach the budget  */
const float kPruneError = 0.05f;   /* pruning removes pieces below this size  */

const int kRepairRounds = 4;

/* One id per distinct position: seams split vertices, topology must not care. */
std::vector<uint32_t> point_ids(const TriMesh &m) {
    std::map<std::array<long long, 3>, uint32_t> ids;
    std::vector<uint32_t> point(m.pos.size());
    for (size_t i = 0; i < m.pos.size(); ++i) {
        const V3 &p = m.pos[i];
        const std::array<long long, 3> key{ std::llround(p.x * 1e5), std::llround(p.y * 1e5),
                                            std::llround(p.z * 1e5) };
        point[i] = ids.emplace(key, static_cast<uint32_t>(ids.size())).first->second;
    }
    return point;
}

void keep_triangles(TriMesh &m, const std::vector<bool> &drop) {
    std::vector<uint32_t> kept;
    for (size_t t = 0; t < drop.size(); ++t)
        if (!drop[t]) kept.insert(kept.end(), m.idx.begin() + t * 3, m.idx.begin() + t * 3 + 3);
    m.idx.swap(kept);
}

/* Edge collapse can leave "fins": two triangles on the same three points,
 * facing opposite ways. They enclose nothing and make their edges non
 * manifold, so both go. */
void drop_fins(TriMesh &m) {
    const std::vector<uint32_t> point = point_ids(m);
    std::map<std::array<uint32_t, 3>, std::vector<size_t>> faces;
    for (size_t t = 0; t < m.triangle_count(); ++t) {
        std::array<uint32_t, 3> f{ point[m.idx[t * 3]], point[m.idx[t * 3 + 1]], point[m.idx[t * 3 + 2]] };
        std::sort(f.begin(), f.end());
        faces[f].push_back(t);
    }
    std::vector<bool> drop(m.triangle_count(), false);
    for (const auto &face : faces)
        for (size_t i = 0; i + 1 < face.second.size(); i += 2) drop[face.second[i]] = drop[face.second[i + 1]] = true;
    keep_triangles(m, drop);
}

/* Collapse can also pinch two sheets onto one edge (four triangles share it).
 * Closing that edge to a point removes them and leaves the surface closed.
 * Returns false when there was nothing to do. */
bool close_pinched_edges(TriMesh &m) {
    const std::vector<uint32_t> point = point_ids(m);
    std::map<std::pair<uint32_t, uint32_t>, std::vector<std::pair<uint32_t, uint32_t>>> edges;
    for (size_t t = 0; t < m.idx.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = m.idx[t + k], b = m.idx[t + (k + 1) % 3];
            edges[std::minmax(point[a], point[b])].push_back({ a, b });
        }
    std::map<uint32_t, V3> moved;   /* point id -> where it goes */
    for (const auto &e : edges) {
        if (e.second.size() <= 2 || moved.count(e.first.first) || moved.count(e.first.second)) continue;
        const auto &use = e.second.front();
        const uint32_t stays = point[use.first] == e.first.first ? use.first : use.second;
        moved[e.first.second] = m.pos[stays];
        moved[e.first.first] = m.pos[stays];
    }
    if (moved.empty()) return false;
    std::vector<uint32_t> after;
    for (size_t i = 0; i < m.pos.size(); ++i) {
        auto it = moved.find(point[i]);
        if (it != moved.end()) m.pos[i] = it->second;
    }
    after = point_ids(m);
    std::vector<bool> drop(m.triangle_count(), false);
    for (size_t t = 0; t < drop.size(); ++t) {
        const uint32_t a = after[m.idx[t * 3]], b = after[m.idx[t * 3 + 1]], c = after[m.idx[t * 3 + 2]];
        drop[t] = a == b || b == c || a == c;
    }
    keep_triangles(m, drop);
    return true;
}

void repair(TriMesh &m) {
    drop_fins(m);
    for (int round = 0; round < kRepairRounds && close_pinched_edges(m); ++round) drop_fins(m);
}

/* Copies the vertices the new index list still uses, in first use order. */
TriMesh compact(const TriMesh &m, const std::vector<unsigned int> &idx) {
    TriMesh out;
    std::vector<uint32_t> remap(m.pos.size(), 0xffffffffu);
    for (unsigned int i : idx) {
        if (remap[i] == 0xffffffffu) {
            remap[i] = static_cast<uint32_t>(out.pos.size());
            out.pos.push_back(m.pos[i]);
            if (!m.nrm.empty()) out.nrm.push_back(m.nrm[i]);
            if (!m.uv.empty()) out.uv.push_back(m.uv[i]);
            if (!m.skin.empty()) out.skin.push_back(m.skin[i]);
        }
        out.idx.push_back(remap[i]);
    }
    return out;
}

} // namespace

TriMesh simplify(const TriMesh &m, size_t target_triangles, bool drop_small) {
    if (m.triangle_count() <= target_triangles || m.empty()) return m;
    std::vector<float> positions, attributes;
    std::vector<float> weights;
    if (!m.nrm.empty()) weights.insert(weights.end(), 3, kNormalWeight);
    if (!m.uv.empty()) weights.insert(weights.end(), 2, kUvWeight);
    positions.reserve(m.pos.size() * 3);
    for (size_t i = 0; i < m.pos.size(); ++i) {
        const V3 &p = m.pos[i];
        positions.insert(positions.end(), { float(p.x), float(p.y), float(p.z) });
        if (!m.nrm.empty())
            attributes.insert(attributes.end(), { float(m.nrm[i].x), float(m.nrm[i].y), float(m.nrm[i].z) });
        if (!m.uv.empty()) attributes.insert(attributes.end(), { m.uv[i][0], m.uv[i][1] });
    }
    std::vector<unsigned int> out(m.idx.size());
    const float *attr = attributes.empty() ? nullptr : attributes.data();
    /* a distant level may also collapse across UV seams, which otherwise stop
     * the reduction at the chart borders of an unwrapped mesh */
    const unsigned int options = drop_small ? meshopt_SimplifyPrune | meshopt_SimplifyPermissive
                                            : meshopt_SimplifyRegularize;
    const size_t count = meshopt_simplifyWithAttributes(
        out.data(), m.idx.data(), m.idx.size(), positions.data(), m.pos.size(), 3 * sizeof(float),
        attr, weights.size() * sizeof(float), weights.data(), weights.size(), nullptr,
        target_triangles * 3, drop_small ? kPruneError : kAnyError, options, nullptr);
    out.resize(count);
    TriMesh reduced = compact(m, out);
    repair(reduced);
    return reduced;
}

} // namespace daimodel

#include "check.hpp"

#include "json_write.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace daimodel {

namespace {

const double kWeld = 1e-5;
const double kStretchLimit = 4.0;
const size_t kListed = 16;   /* locations per problem kind in the report */

struct EdgeUse {
    int forward = 0, backward = 0;
};
using Edges = std::map<std::pair<uint32_t, uint32_t>, EdgeUse>;

Edges count_edges(const TriMesh &m) {
    Edges edges;
    for (size_t t = 0; t < m.idx.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = m.idx[t + k], b = m.idx[t + (k + 1) % 3];
            EdgeUse &e = edges[{ std::min(a, b), std::max(a, b) }];
            (a < b ? e.forward : e.backward) += 1;
        }
    return edges;
}

uint32_t root_of(std::vector<uint32_t> &parent, uint32_t v) {
    while (parent[v] != v) v = parent[v] = parent[parent[v]];
    return v;
}

/* Connected boundary edges form one hole. */
std::vector<Hole> group_holes(const TriMesh &m, const std::vector<std::pair<uint32_t, uint32_t>> &open) {
    std::vector<uint32_t> parent(m.pos.size());
    for (uint32_t i = 0; i < parent.size(); ++i) parent[i] = i;
    for (const auto &e : open) parent[root_of(parent, e.first)] = root_of(parent, e.second);
    std::map<uint32_t, Hole> loops;
    for (const auto &e : open) {
        Hole &h = loops[root_of(parent, e.first)];
        h.centre = add(h.centre, mul(add(m.pos[e.first], m.pos[e.second]), 0.5));
        ++h.edges;
    }
    std::vector<Hole> out;
    for (auto &entry : loops) {
        entry.second.centre = mul(entry.second.centre, 1.0 / entry.second.edges);
        out.push_back(entry.second);
    }
    std::stable_sort(out.begin(), out.end(), [](const Hole &a, const Hole &b) { return a.edges > b.edges; });
    return out;
}

const double kCollapsed = std::numeric_limits<double>::infinity();

/* Anisotropy of the map uv -> surface: ratio of the singular values. */
double uv_stretch(const TriMesh &m, size_t t) {
    const uint32_t a = m.idx[t * 3], b = m.idx[t * 3 + 1], c = m.idx[t * 3 + 2];
    const V3 e1 = sub(m.pos[b], m.pos[a]), e2 = sub(m.pos[c], m.pos[a]);
    const double du1 = m.uv[b][0] - m.uv[a][0], dv1 = m.uv[b][1] - m.uv[a][1];
    const double du2 = m.uv[c][0] - m.uv[a][0], dv2 = m.uv[c][1] - m.uv[a][1];
    const double det = du1 * dv2 - du2 * dv1;
    if (std::fabs(det) < 1e-14) return kCollapsed;
    const V3 su = mul(sub(mul(e1, dv2), mul(e2, dv1)), 1 / det);
    const V3 sv = mul(sub(mul(e2, du1), mul(e1, du2)), 1 / det);
    const double e = dot(su, su), f = dot(su, sv), g = dot(sv, sv);
    const double root = std::sqrt((e - g) * (e - g) + 4 * f * f);
    const double small = (e + g - root) * 0.5;
    return small > 1e-18 ? std::sqrt((e + g + root) * 0.5 / small) : kCollapsed;
}

void check_triangles(const TriMesh &welded, const TriMesh &original, CheckReport &r) {
    for (size_t t = 0; t < welded.triangle_count(); ++t)
        if (length(face_normal(welded, t)) < 1e-10) ++r.degenerate;
    r.degenerate += original.triangle_count() - welded.triangle_count();
    if (original.uv.empty()) return;
    r.has_uv = true;
    for (size_t t = 0; t < original.triangle_count(); ++t) {
        /* slivers have no meaningful mapping; they are counted above */
        if (length(face_normal(original, t)) < 1e-8) continue;
        const double ratio = uv_stretch(original, t);
        if (ratio <= kStretchLimit) continue;
        const uint32_t *i = &original.idx[t * 3];
        const V3 centre = mul(add(add(original.pos[i[0]], original.pos[i[1]]), original.pos[i[2]]), 1.0 / 3);
        if (ratio == kCollapsed) {
            r.collapsed_uv_at.push_back(centre);
            continue;
        }
        r.stretched.push_back(Stretch{ centre, ratio });
    }
    r.stretched_triangles = r.stretched.size();
    r.collapsed_uv_triangles = r.collapsed_uv_at.size();
    std::stable_sort(r.stretched.begin(), r.stretched.end(),
                     [](const Stretch &a, const Stretch &b) { return a.ratio > b.ratio; });
    if (r.stretched.size() > kListed) r.stretched.resize(kListed);
}

template <class T, class Fn> std::string list(const std::vector<T> &items, Fn &&fn) {
    std::string out = "[";
    for (size_t i = 0; i < items.size() && i < kListed; ++i) out += (i ? "," : "") + fn(items[i]);
    return out + "]";
}

} // namespace

CheckReport check_mesh(const TriMesh &m) {
    CheckReport r;
    const TriMesh welded = weld(m, kWeld);
    r.triangles = m.triangle_count();
    r.vertices = m.pos.size();
    bounds(m, &r.lo, &r.hi);
    std::vector<std::pair<uint32_t, uint32_t>> open;
    for (const auto &entry : count_edges(welded)) {
        const EdgeUse &e = entry.second;
        const V3 mid = mul(add(welded.pos[entry.first.first], welded.pos[entry.first.second]), 0.5);
        if (e.forward + e.backward == 1) open.push_back(entry.first);
        else if (e.forward + e.backward > 2) r.nonmanifold_at.push_back(mid);
        else if (e.forward != 1) r.flipped_at.push_back(mid);
    }
    r.open_edges = open.size();
    r.nonmanifold_edges = r.nonmanifold_at.size();
    r.flipped_edges = r.flipped_at.size();
    r.holes = group_holes(welded, open);
    check_triangles(welded, m, r);
    return r;
}

std::string to_json(const CheckReport &r) {
    std::string out = "{";
    auto field = [&](const char *name, const std::string &value) {
        out += (out.size() > 1 ? ",\"" : "\"") + std::string(name) + "\":" + value;
    };
    field("clean", r.clean() ? "true" : "false");
    field("triangles", std::to_string(r.triangles));
    field("vertices", std::to_string(r.vertices));
    field("bounds", "[" + json_point(r.lo) + "," + json_point(r.hi) + "]");
    field("open_edges", std::to_string(r.open_edges));
    field("holes", list(r.holes, [](const Hole &h) {
              return "{\"at\":" + json_point(h.centre) + ",\"edges\":" + std::to_string(h.edges) + "}";
          }));
    field("nonmanifold_edges", std::to_string(r.nonmanifold_edges));
    field("nonmanifold_at", list(r.nonmanifold_at, [](const V3 &p) { return json_point(p); }));
    field("flipped_edges", std::to_string(r.flipped_edges));
    field("flipped_at", list(r.flipped_at, [](const V3 &p) { return json_point(p); }));
    field("degenerate_triangles", std::to_string(r.degenerate));
    field("has_uv", r.has_uv ? "true" : "false");
    field("collapsed_uv_triangles", std::to_string(r.collapsed_uv_triangles));
    field("collapsed_uv_at", list(r.collapsed_uv_at, [](const V3 &p) { return json_point(p); }));
    field("stretched_uv_triangles", std::to_string(r.stretched_triangles));
    field("stretched_uv", list(r.stretched, [](const Stretch &s) {
              return "{\"at\":" + json_point(s.centre) + ",\"ratio\":" + json_number(s.ratio) + "}";
          }));
    return out + "}";
}

} // namespace daimodel

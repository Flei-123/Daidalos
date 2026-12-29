#include "mesh.hpp"

#include <array>
#include <cmath>
#include <map>
#include <tuple>

namespace daimodel {

namespace {

const double kRadPerDeg = 3.14159265358979323846 / 180.0;

template <class T>
void append_attribute(std::vector<T> &dst, size_t dst_count, const std::vector<T> &src, size_t src_count) {
    if (dst.empty() && src.empty()) return;
    dst.resize(dst_count);
    if (src.empty()) dst.resize(dst_count + src_count);
    else dst.insert(dst.end(), src.begin(), src.end());
}

using GridKey = std::tuple<long long, long long, long long>;

GridKey grid_key(V3 p, double tolerance) {
    return GridKey(std::llround(p.x / tolerance), std::llround(p.y / tolerance), std::llround(p.z / tolerance));
}

void eat(uint64_t &h, const void *data, size_t n) {
    const unsigned char *b = static_cast<const unsigned char *>(data);
    for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
}

void append_morphs(TriMesh &dst, uint32_t dn, const std::vector<Morph> &src) {
    for (const Morph &m : src) {
        Morph *same = nullptr;
        for (Morph &d : dst.morphs) if (d.name == m.name) same = &d;
        if (!same) { dst.morphs.push_back({ m.name, {}, {}, {} }); same = &dst.morphs.back(); }
        for (uint32_t v : m.at) same->at.push_back(dn + v);
        same->move.insert(same->move.end(), m.move.begin(), m.move.end());
        same->turn.insert(same->turn.end(), m.turn.begin(), m.turn.end());
    }
}

} // namespace

void append(TriMesh &dst, const TriMesh &src) {
    const size_t dn = dst.pos.size(), sn = src.pos.size();
    append_attribute(dst.nrm, dn, src.nrm, sn);
    append_attribute(dst.uv, dn, src.uv, sn);
    append_attribute(dst.skin, dn, src.skin, sn);
    append_morphs(dst, uint32_t(dn), src.morphs);
    dst.pos.insert(dst.pos.end(), src.pos.begin(), src.pos.end());
    for (uint32_t i : src.idx) dst.idx.push_back(i + static_cast<uint32_t>(dn));
}

V3 rotate_euler(V3 p, V3 deg) {
    const double cx = std::cos(deg.x * kRadPerDeg), sx = std::sin(deg.x * kRadPerDeg);
    const double cy = std::cos(deg.y * kRadPerDeg), sy = std::sin(deg.y * kRadPerDeg);
    const double cz = std::cos(deg.z * kRadPerDeg), sz = std::sin(deg.z * kRadPerDeg);
    V3 a = v3(p.x, p.y * cx - p.z * sx, p.y * sx + p.z * cx);
    V3 b = v3(a.x * cy + a.z * sy, a.y, -a.x * sy + a.z * cy);
    return v3(b.x * cz - b.y * sz, b.x * sz + b.y * cz, b.z);
}

void transform(TriMesh &m, V3 move, V3 rotate_deg, V3 scale) {
    for (V3 &p : m.pos)
        p = add(rotate_euler(v3(p.x * scale.x, p.y * scale.y, p.z * scale.z), rotate_deg), move);
    for (V3 &n : m.nrm) {
        /* normals take the inverse scale or a squashed sphere lights wrongly */
        V3 s = v3(n.x / scale.x, n.y / scale.y, n.z / scale.z);
        n = normalise(rotate_euler(s, rotate_deg));
    }
    if (scale.x * scale.y * scale.z < 0)
        for (size_t t = 0; t + 2 < m.idx.size(); t += 3) std::swap(m.idx[t + 1], m.idx[t + 2]);
}

TriMesh weld(const TriMesh &m, double tolerance) {
    TriMesh out;
    std::map<GridKey, uint32_t> seen;
    std::vector<uint32_t> remap(m.pos.size());
    for (size_t i = 0; i < m.pos.size(); ++i) {
        auto ins = seen.emplace(grid_key(m.pos[i], tolerance), static_cast<uint32_t>(out.pos.size()));
        if (ins.second) {
            out.pos.push_back(m.pos[i]);
            if (!m.skin.empty()) out.skin.push_back(m.skin[i]);
        }
        remap[i] = ins.first->second;
    }
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        uint32_t a = remap[m.idx[t]], b = remap[m.idx[t + 1]], c = remap[m.idx[t + 2]];
        if (a == b || b == c || a == c) continue;
        out.idx.insert(out.idx.end(), { a, b, c });
    }
    return out;
}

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

V3 face_normal(const TriMesh &m, size_t t) {
    const V3 &a = m.pos[m.idx[t * 3]];
    return cross(sub(m.pos[m.idx[t * 3 + 1]], a), sub(m.pos[m.idx[t * 3 + 2]], a));
}

void compute_normals(TriMesh &m, double crease_deg) {
    const double limit = std::cos(crease_deg * kRadPerDeg);
    const size_t vcount = m.pos.size();
    struct Group { V3 first; V3 sum; uint32_t vertex; };
    std::vector<std::vector<Group>> groups(vcount);
    std::vector<uint32_t> corner(m.idx.size());

    for (size_t t = 0; t < m.triangle_count(); ++t) {
        const V3 area = face_normal(m, t);
        const V3 dir = normalise(area);
        for (int k = 0; k < 3; ++k) {
            const uint32_t v = m.idx[t * 3 + k];
            Group *hit = nullptr;
            for (Group &g : groups[v])
                if (dot(g.first, dir) >= limit) { hit = &g; break; }
            if (!hit) {
                uint32_t id = v;
                if (!groups[v].empty()) {
                    id = static_cast<uint32_t>(m.pos.size());
                    m.pos.push_back(m.pos[v]);
                    if (!m.uv.empty()) m.uv.push_back(m.uv[v]);
                    if (!m.skin.empty()) m.skin.push_back(m.skin[v]);
                }
                groups[v].push_back(Group{ dir, v3(0, 0, 0), id });
                hit = &groups[v].back();
            }
            hit->sum = add(hit->sum, area);
            corner[t * 3 + k] = hit->vertex;
        }
    }
    m.idx = corner;
    m.nrm.assign(m.pos.size(), v3(0, 1, 0));
    for (const auto &list : groups)
        for (const Group &g : list) m.nrm[g.vertex] = normalise(g.sum);
}

TriMesh from_solid(const daiblock::Solid &solid) {
    const daiblock::Mesh flat = daiblock::finalise(solid);
    TriMesh out;
    for (const dai_vertex &v : flat.verts) out.pos.push_back(v3(v.position.x, v.position.y, v.position.z));
    out.idx = flat.idx;
    return weld(out, 1e-5);
}

void bounds(const TriMesh &m, V3 *lo, V3 *hi) {
    V3 a = v3(1e30, 1e30, 1e30), b = v3(-1e30, -1e30, -1e30);
    for (const V3 &p : m.pos) {
        a = v3(std::fmin(a.x, p.x), std::fmin(a.y, p.y), std::fmin(a.z, p.z));
        b = v3(std::fmax(b.x, p.x), std::fmax(b.y, p.y), std::fmax(b.z, p.z));
    }
    *lo = a;
    *hi = b;
}

uint64_t digest(const TriMesh &m) {
    uint64_t h = 1469598103934665603ull;
    for (const V3 &p : m.pos) { eat(h, &p.x, sizeof(double)); eat(h, &p.y, sizeof(double)); eat(h, &p.z, sizeof(double)); }
    for (const V3 &p : m.nrm) { eat(h, &p.x, sizeof(double)); eat(h, &p.y, sizeof(double)); eat(h, &p.z, sizeof(double)); }
    for (const Uv &u : m.uv) eat(h, u.data(), sizeof(float) * 2);
    for (const Weights &w : m.skin) { eat(h, w.joint.data(), 4); eat(h, w.weight.data(), sizeof(float) * 4); }
    for (uint32_t i : m.idx) eat(h, &i, sizeof(i));
    return h;
}

} // namespace daimodel

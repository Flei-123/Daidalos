#include "backs.hpp"

#include <algorithm>
#include <map>

namespace daihuman {

using namespace daimodel;

namespace {

const double LOOKS_IN = 0.09;          /* metres */
/* On the very same points a coarser level would take front and back for a fold in the
 * mesh and remove both. */
const double GAP = 0.0003;

/* Vertices are split where the picture has a seam, places are not. */
std::vector<V3> open_places(const TriMesh &m) {
    using Place = std::array<double, 3>;
    const auto place = [&](uint32_t v) { return Place{ m.pos[v].x, m.pos[v].y, m.pos[v].z }; };
    std::map<std::pair<Place, Place>, int> uses;
    for (size_t t = 0; t < m.idx.size(); t += 3)
        for (size_t k = 0; k < 3; ++k) {
            const Place a = place(m.idx[t + k]), b = place(m.idx[t + (k + 1) % 3]);
            ++uses[{ std::min(a, b), std::max(a, b) }];
        }
    std::vector<V3> out;
    for (const auto &edge : uses)
        if (edge.second == 1) out.push_back(v3(edge.first.first[0], edge.first.first[1], edge.first.first[2]));
    return out;
}

std::vector<bool> near_hem(const TriMesh &m) {
    const std::vector<V3> open = open_places(m);
    std::vector<bool> out;
    for (const V3 &p : m.pos)
        out.push_back(std::any_of(open.begin(), open.end(), [&](const V3 &o) { return length(sub(p, o)) < LOOKS_IN; }));
    return out;
}

template <class T> std::vector<T> chosen(const std::vector<T> &all, const std::vector<uint32_t> &from) {
    std::vector<T> out;
    if (!all.empty()) for (uint32_t v : from) out.push_back(all[v]);
    return out;
}

/* The triangles that touch a wanted vertex, with only the vertices they need. */
TriMesh part_of(const TriMesh &m, const std::vector<bool> &wanted) {
    const uint32_t NONE = ~0u;
    std::vector<uint32_t> now(m.pos.size(), NONE), from;
    TriMesh out;
    for (size_t t = 0; t < m.idx.size(); t += 3) {
        const uint32_t *v = &m.idx[t];
        if (wanted[v[0]] || wanted[v[1]] || wanted[v[2]]) out.idx.insert(out.idx.end(), v, v + 3);
    }
    for (uint32_t v : out.idx) now[v] = 0;
    for (uint32_t v = 0; v < now.size(); ++v)          /* in the old order: morphs name their vertices rising */
        if (now[v] != NONE) { now[v] = uint32_t(from.size()); from.push_back(v); }
    for (uint32_t &v : out.idx) v = now[v];
    out.pos = chosen(m.pos, from);
    out.nrm = chosen(m.nrm, from);
    out.uv = chosen(m.uv, from);
    out.skin = chosen(m.skin, from);
    for (const Morph &all : m.morphs) {
        Morph some{ all.name, {}, {}, {} };
        for (size_t i = 0; i < all.at.size(); ++i) {
            if (now[all.at[i]] == NONE) continue;
            some.at.push_back(now[all.at[i]]);
            some.move.push_back(all.move[i]);
            some.turn.push_back(all.turn[i]);
        }
        out.morphs.push_back(std::move(some));
    }
    return out;
}

} // namespace

void add_backs(Backs backs, TriMesh *m) {
    TriMesh back = backs == Backs::HEMS ? part_of(*m, near_hem(*m)) : *m;
    for (size_t v = 0; v < back.pos.size(); ++v) back.pos[v] = sub(back.pos[v], mul(back.nrm[v], GAP));
    for (size_t t = 0; t < back.idx.size(); t += 3) std::swap(back.idx[t + 1], back.idx[t + 2]);
    if (backs != Backs::STRANDS) {
        for (V3 &n : back.nrm) n = mul(n, -1);
        for (Morph &shape : back.morphs) for (V3 &t : shape.turn) t = mul(t, -1);
    }
    append(*m, back);
}

} // namespace daihuman

#include "thin_out.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace daimodel {

namespace {

const double kTinyShare = 0.1;      /* of the mesh diagonal */
/* A folded card of leaves has no edge to collapse either, so it counts as tiny up
 * to a larger size; grown for a coarser level it may take that share as well. */
const size_t kCardTriangles = 4;
const double kCardShare = 0.35;
/* A level with 1/n of the needles is seen from n times as far, so there they may
 * grow by more than its square root; this only stops odd meshes. */
const double kMaxEnlargement = 6;

struct Piece {
    std::vector<uint32_t> triangles;
    V3                    lo, hi;
    double                size = 0;     /* share of the mesh diagonal */
    bool                  tiny = false;
};

uint32_t root_of(std::vector<uint32_t> &parent, uint32_t i) {
    while (parent[i] != i) i = parent[i] = parent[parent[i]];
    return i;
}

/* Connected pieces in the order their first triangle appears, which for
 * scattered shapes runs along the branch. */
std::vector<Piece> pieces_of(const TriMesh &m) {
    const std::vector<uint32_t> point = point_ids(m);
    std::vector<uint32_t> parent(m.pos.size());
    std::iota(parent.begin(), parent.end(), 0);
    for (size_t t = 0; t < m.idx.size(); t += 3)
        for (int k = 1; k < 3; ++k)
            parent[root_of(parent, point[m.idx[t + k]])] = root_of(parent, point[m.idx[t]]);

    std::map<uint32_t, size_t> index;
    std::vector<Piece> pieces;
    for (uint32_t t = 0; t < m.triangle_count(); ++t) {
        const auto found = index.emplace(root_of(parent, point[m.idx[t * 3]]), pieces.size());
        if (found.second) {
            pieces.emplace_back();
            pieces.back().lo = pieces.back().hi = m.pos[m.idx[t * 3]];
        }
        Piece &p = pieces[found.first->second];
        p.triangles.push_back(t);
        for (int k = 0; k < 3; ++k) {
            const V3 &q = m.pos[m.idx[t * 3 + k]];
            p.lo = v3(std::min(p.lo.x, q.x), std::min(p.lo.y, q.y), std::min(p.lo.z, q.z));
            p.hi = v3(std::max(p.hi.x, q.x), std::max(p.hi.y, q.y), std::max(p.hi.z, q.z));
        }
    }
    V3 lo, hi;
    bounds(m, &lo, &hi);
    const double diagonal = length(sub(hi, lo));
    for (Piece &p : pieces) {
        const double share = p.triangles.size() <= kCardTriangles ? kCardShare : kTinyShare;
        p.size = length(sub(p.hi, p.lo)) / diagonal;
        p.tiny = p.size < share;
    }
    return pieces;
}

size_t tiny_triangles(const std::vector<Piece> &pieces) {
    size_t count = 0;
    for (const Piece &p : pieces) if (p.tiny) count += p.triangles.size();
    return count;
}

void add_piece(TriMesh &out, const TriMesh &m, const Piece &p, double scale) {
    const V3 centre = mul(add(p.lo, p.hi), 0.5);
    std::map<uint32_t, uint32_t> copied;
    for (uint32_t t : p.triangles)
        for (int k = 0; k < 3; ++k) {
            const uint32_t from = m.idx[t * 3 + k];
            const auto found = copied.emplace(from, static_cast<uint32_t>(out.pos.size()));
            if (found.second) {
                out.pos.push_back(add(centre, mul(sub(m.pos[from], centre), scale)));
                if (!m.nrm.empty()) out.nrm.push_back(m.nrm[from]);
                if (!m.uv.empty()) out.uv.push_back(m.uv[from]);
                if (!m.skin.empty()) out.skin.push_back(m.skin[from]);
            }
            out.idx.push_back(found.first->second);
        }
}

} // namespace

bool is_cloud(const TriMesh &m) {
    return !m.empty() && tiny_triangles(pieces_of(m)) * 2 > m.triangle_count();
}

void split_cloud(const TriMesh &m, TriMesh *tiny, TriMesh *rest) {
    for (const Piece &p : pieces_of(m)) add_piece(p.tiny ? *tiny : *rest, m, p, 1.0);
}

TriMesh thin_out(const TriMesh &m, size_t target_triangles) {
    if (m.triangle_count() <= target_triangles) return m;
    const std::vector<Piece> pieces = pieces_of(m);
    const size_t tiny = tiny_triangles(pieces), rest = m.triangle_count() - tiny;
    if (!tiny) return m;
    const double share = target_triangles > rest ? double(target_triangles - rest) / tiny : 0.0;
    const double scale = share > 0 ? std::min(kMaxEnlargement, 1 / std::sqrt(share)) : 1.0;
    TriMesh out;
    double due = 0.5;       /* a piece is kept whenever this passes one */
    for (const Piece &p : pieces) {
        if (!p.tiny) { add_piece(out, m, p, 1.0); continue; }
        due += share;
        if (due < 1) continue;
        due -= 1;
        add_piece(out, m, p, std::min(scale, std::max(1.0, kCardShare / p.size)));
    }
    return out;
}

} // namespace daimodel

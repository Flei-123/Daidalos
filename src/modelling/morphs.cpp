#include "morphs.hpp"

#include "bvh.hpp"

#include <algorithm>

namespace daimodel {

namespace {

const double kSameSpot = 0.004;       /* metres a thinned out vertex may have slid off the surface */
const double kNothing = 1e-6;         /* metres */

/* Dense for one shape at a time: looking a vertex up is what this is for. */
struct Dense {
    std::vector<V3> move, turn;
    explicit Dense(size_t n) : move(n, v3(0, 0, 0)), turn(n, v3(0, 0, 0)) {}
    void load(const Morph &m) {
        for (size_t i = 0; i < m.at.size(); ++i) { move[m.at[i]] = m.move[i]; turn[m.at[i]] = m.turn[i]; }
    }
    void clear(const Morph &m) {
        for (uint32_t v : m.at) move[v] = turn[v] = v3(0, 0, 0);
    }
};

struct Spot { uint32_t vertex; std::array<uint32_t, 3> corner; std::array<double, 3> share; };

std::vector<Spot> spots_on(const TriMesh &leader, double reach, const TriMesh &m) {
    std::vector<Spot> out;
    const Bvh surface(leader);
    for (uint32_t i = 0; i < m.pos.size(); ++i) {
        Hit hit;
        if (!surface.closest(m.pos[i], reach, &hit)) continue;
        const uint32_t *c = &leader.idx[size_t(hit.triangle) * 3];
        out.push_back({ i, { { c[0], c[1], c[2] } }, { { 1 - hit.u - hit.v, hit.u, hit.v } } });
    }
    return out;
}

} // namespace

void take_morphs(const TriMesh &leader, double reach, TriMesh &m) {
    if (leader.morphs.empty()) return;
    const std::vector<Spot> spots = spots_on(leader, reach, m);
    Dense dense(leader.pos.size());
    TriMesh carrier;
    for (const Morph &shape : leader.morphs) {
        dense.load(shape);
        Morph out;
        out.name = shape.name;
        for (const Spot &s : spots) {
            V3 move = v3(0, 0, 0), turn = v3(0, 0, 0);
            for (size_t k = 0; k < 3; ++k) {
                move = add(move, mul(dense.move[s.corner[k]], s.share[k]));
                turn = add(turn, mul(dense.turn[s.corner[k]], s.share[k]));
            }
            if (length(move) < kNothing) continue;
            out.at.push_back(s.vertex);
            out.move.push_back(move);
            out.turn.push_back(turn);
        }
        dense.clear(shape);
        carrier.morphs.push_back(std::move(out));
    }
    if (m.morphs.empty()) m.morphs.swap(carrier.morphs);
}

void carry_morphs(const TriMesh &full, TriMesh &coarse) {
    coarse.morphs.clear();
    take_morphs(full, kSameSpot, coarse);
}

} // namespace daimodel

#include "autorig.hpp"
#include "points.hpp"

#include "../../modelling/skin.hpp"

#include <numeric>

namespace daimotion {
namespace autorig {

namespace {

const double kSmallPiece = 0.14;   /* of the body height: buttons, buckles, badges */
/* Smoothing rounds: fewer leave the crotch of a finely meshed figure with two
 * thighs side by side, which tear apart at each step. */
const int kSoften = 16;

size_t root_of(std::vector<size_t> &up, size_t i) {
    while (up[i] != i) i = up[i] = up[up[i]];
    return i;
}

/* A badge or a buckle that bends looks broken: it follows one place as a whole. */
void stiffen_small_pieces(TriMesh &m, double height) {
    std::vector<size_t> up(m.pos.size());
    std::iota(up.begin(), up.end(), 0);
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3)
        for (int k = 1; k < 3; ++k) up[root_of(up, m.idx[t + k])] = root_of(up, m.idx[t]);
    std::vector<std::vector<size_t>> pieces(m.pos.size());
    for (size_t i = 0; i < m.pos.size(); ++i) pieces[root_of(up, i)].push_back(i);
    for (const std::vector<size_t> &piece : pieces) {
        if (piece.empty()) continue;
        std::vector<V3> at;
        for (size_t i : piece) at.push_back(m.pos[i]);
        const Box box = box_of(at);
        if (length(sub(box.high, box.low)) > kSmallPiece * height) continue;
        const daimodel::Weights w = m.skin[piece[piece.size() / 2]];
        for (size_t i : piece) m.skin[i] = w;
    }
}

} // namespace

void weigh(TriMesh &body, const daimodel::Skeleton &skeleton) {
    daimodel::bind_skin(body, skeleton, {}, kSoften);
    const Box box = box_of(body.pos);
    stiffen_small_pieces(body, box.high.y - box.low.y);
}

} // namespace autorig
} // namespace daimotion

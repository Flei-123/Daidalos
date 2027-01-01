// A falling chunk collides with a few boxes around groups of its pieces: the
// solver pays per box, and a ruin of hundreds of panels would cost milliseconds.
#include "contact.hpp"

#include "dai_vecmath.hpp"

#include <algorithm>

using namespace daimath;

namespace daidestruct {
namespace {

const float SLACK = 0.82f;   // of a box: chunks start out touching and must not burst apart

float part_of(dai_vec3 v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

// A box turned like the middle piece: a flat group of panels stays as thin as its panels.
Piece around(const std::vector<Piece> &pieces) {
    const dai_quat turn = pieces[pieces.size() / 2].turn;
    const dai_quat back = conjugate(turn);
    dai_vec3 low{ 1e9f, 1e9f, 1e9f }, high{ -1e9f, -1e9f, -1e9f };
    for (Piece p : pieces) {
        const dai_vec3 at = rotate(back, p.center);
        p.turn = qmul(back, p.turn);
        const dai_vec3 r = world_reach(p);
        low = { std::min(low.x, at.x - r.x), std::min(low.y, at.y - r.y), std::min(low.z, at.z - r.z) };
        high = { std::max(high.x, at.x + r.x), std::max(high.y, at.y + r.y), std::max(high.z, at.z + r.z) };
    }
    Piece box;
    box.turn = turn;
    box.center = rotate(turn, scaled(sum(low, high), 0.5f));
    box.half = scaled(difference(high, low), 0.5f * SLACK);
    return box;
}

void split(std::vector<Piece> pieces, size_t boxes, std::vector<Piece> *out) {
    if (pieces.size() == 1) { out->push_back(pieces.front()); return; }
    if (boxes < 2) { out->push_back(around(pieces)); return; }
    const dai_vec3 size = around(pieces).half;
    const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
    const auto middle = pieces.begin() + pieces.size() / 2;
    std::nth_element(pieces.begin(), middle, pieces.end(), [axis](const Piece &a, const Piece &b) {
        return part_of(a.center, axis) < part_of(b.center, axis);
    });
    split({ pieces.begin(), middle }, boxes / 2, out);
    split({ middle, pieces.end() }, boxes - boxes / 2, out);
}

}  // namespace

std::vector<Piece> coarse_boxes(const std::vector<Piece> &pieces, size_t most) {
    std::vector<Piece> out;
    if (!pieces.empty()) split(pieces, most, &out);
    return out;
}

}  // namespace daidestruct

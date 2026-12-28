#include "blink.hpp"

#include <algorithm>

namespace daifilm {
namespace {

// Part of a blink the eyes stay shut around the cut, so the jump cannot be seen.
const double SHUT = 0.16;

double smooth(double t) {
    t = std::min(1.0, std::max(0.0, t));
    return t * t * (3 - 2 * t);
}

// How shut the eyes are while they open again, `t` from 0 (shut) to 1 (open).
double opening(double t, bool tired) {
    if (!tired) return 1 - smooth(t);
    // half open, sinking once more, then awake
    if (t < 0.35) return 1 - 0.6 * smooth(t / 0.35);
    if (t < 0.6) return 0.4 + 0.45 * smooth((t - 0.35) / 0.25);
    return 0.85 * (1 - smooth((t - 0.6) / 0.4));
}

}  // namespace

float lids_at(const Film &film, double time) {
    double shut = 0;
    for (const Shot &shot : film.shots) {
        if (shot.blink <= 0) continue;
        const double half = shot.blink / 2, hold = half * SHUT, away = time - shot.start;
        if (away < -half || away > half) continue;
        // tired lids fall late and fast, awake ones evenly
        const double closed = smooth((away + half) / (half - hold));
        const double value = away < -hold ? (shot.tired ? closed * closed : closed)
                             : away <= hold ? 1.0
                                            : opening((away - hold) / (half - hold), shot.tired);
        shut = std::max(shut, value);
    }
    return (float)shut;
}

}  // namespace daifilm

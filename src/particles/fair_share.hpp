// Shares the particle pool among emitters that together want more than it holds. Small ones
// get all they ask for and the large ones split the rest, so that a sky full of snow gets
// thinner instead of starving the fire that is lit later.
#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace daiparticles {

// Room kept free for bursts and for lifetimes that jitter upwards.
constexpr float PLANNED_SHARE_OF_POOL = 0.95f;

// `demands`: particles each emitter would have alive at once. Answers with the part of its
// rate, 0..1, that each may use.
inline std::vector<float> fair_shares(const std::vector<float> &demands, float capacity) {
    std::vector<size_t> smallest_first(demands.size());
    for (size_t i = 0; i < demands.size(); ++i) smallest_first[i] = i;
    std::stable_sort(smallest_first.begin(), smallest_first.end(),
                     [&](size_t a, size_t b) { return demands[a] < demands[b]; });
    std::vector<float> shares(demands.size(), 1.0f);
    float left = capacity * PLANNED_SHARE_OF_POOL;
    for (size_t n = 0; n < smallest_first.size(); ++n) {
        const size_t i = smallest_first[n];
        const float granted = std::min(demands[i], left / (float)(demands.size() - n));
        if (demands[i] > 0) shares[i] = granted / demands[i];
        left -= granted;
    }
    return shares;
}

}  // namespace daiparticles

#include "rhi_vulkan_bounce_grid.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

const ProbeLevel MEDIUM = { 1.0f, { 24, 8, 24 }, 1024, 24 };
const ProbeLevel HIGH = { 0.75f, { 32, 12, 32 }, 3072, 32 };

// A probe's cell: the probe stands in the middle of it.
int cell_of(float metres, float spacing) { return (int)std::floor(std::clamp(metres / spacing, -1e6f, 1e6f) - 0.5f); }

int round_up_to_four(int n) { return (n + 3) / 4 * 4; }

} // namespace

const ProbeLevel &probe_level(bool high) { return high ? HIGH : MEDIUM; }

ProbeGrid place_probes(const ProbeLevel &level, const float low[3], const float high[3], const float eye[3],
                       const ProbeGrid &last) {
    ProbeGrid g;
    g.spacing = level.spacing;
    const bool goes_on = last.spacing == level.spacing;
    for (int a = 0; a < 3; ++a) {
        // one probe of margin on each side: the grid fades out over its last one
        const int from = cell_of(low[a], g.spacing) - 1, to = cell_of(high[a], g.spacing) + 2;
        const int need = to - from + 1;
        const int wanted = std::max(goes_on ? last.count[a] : 0, round_up_to_four(need));
        g.count[a] = std::min(level.most[a], wanted);
        g.first[a] = need <= g.count[a]
                         ? from - (g.count[a] - need) / 2
                         : std::clamp(cell_of(eye[a], g.spacing) - g.count[a] / 2, from, to - g.count[a] + 1);
    }
    return g;
}

bool probe_grid_replaced(const ProbeGrid &last, const ProbeGrid &next) {
    for (int a = 0; a < 3; ++a) {
        if (last.count[a] != next.count[a]) return true;
        if (std::abs(next.first[a] - last.first[a]) > next.count[a] / 2) return true;    // the eye has jumped
    }
    return last.spacing != next.spacing;
}

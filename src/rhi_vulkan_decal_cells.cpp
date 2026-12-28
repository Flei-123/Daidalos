#include "rhi_vulkan_decal_cells.hpp"

#include <algorithm>
#include <cmath>

namespace {

struct CellRange { int from[3], to[3]; };

CellRange cells_around(const DecalBox &b) {
    CellRange range;
    for (int a = 0; a < 3; ++a) {
        const float reach = std::fabs(b.axis[0][a]) * b.half[0] + std::fabs(b.axis[1][a]) * b.half[1] +
                            std::fabs(b.axis[2][a]) * b.half[2];
        range.from[a] = (int)std::floor((b.middle[a] - reach) / DecalCells::CELL);
        range.to[a] = (int)std::floor((b.middle[a] + reach) / DecalCells::CELL);
    }
    return range;
}

// Along the axes of the box only: a large thin sign on a slant has far fewer cells than the
// cube around it. A few cells too many at its corners cost nothing but a look.
bool touches(const DecalBox &b, const int cell[3]) {
    float away[3];
    for (int a = 0; a < 3; ++a) away[a] = ((float)cell[a] + 0.5f) * DecalCells::CELL - b.middle[a];
    for (int i = 0; i < 3; ++i) {
        const float *n = b.axis[i];
        const float reach = 0.5f * DecalCells::CELL * (std::fabs(n[0]) + std::fabs(n[1]) + std::fabs(n[2]));
        if (std::fabs(away[0] * n[0] + away[1] * n[1] + away[2] * n[2]) > b.half[i] + reach) return false;
    }
    return true;
}

} // namespace

uint32_t vk_decal_bucket(int x, int y, int z) {
    const uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
    return (h ^ h >> 15) & (DecalCells::BUCKETS - 1);
}

uint32_t vk_decal_cells_fill(const std::vector<DecalBox> &boxes, DecalCells *out) {
    // Two neighbours may share a bucket: the last decal of each says whether it is in already.
    std::vector<std::vector<uint32_t>> found(DecalCells::BUCKETS);
    for (uint32_t i = 0; i < boxes.size(); ++i) {
        const CellRange r = cells_around(boxes[i]);
        for (int x = r.from[0]; x <= r.to[0]; ++x)
            for (int y = r.from[1]; y <= r.to[1]; ++y)
                for (int z = r.from[2]; z <= r.to[2]; ++z) {
                    const int cell[3] = { x, y, z };
                    std::vector<uint32_t> &bucket = found[vk_decal_bucket(x, y, z)];
                    if ((!bucket.empty() && bucket.back() == i) || !touches(boxes[i], cell)) continue;
                    bucket.push_back(i);
                }
    }
    uint32_t used = 0;
    for (uint32_t b = 0; b < DecalCells::BUCKETS; ++b) {
        // the oldest go first where there are too many
        const uint32_t wanted = std::min<uint32_t>((uint32_t)found[b].size(), DecalCells::MOST);
        const uint32_t kept = std::min(wanted, DecalCells::ENTRIES - used);
        out->buckets[b] = used << 8 | kept;
        std::copy(found[b].end() - kept, found[b].end(), out->entries + used);
        used += kept;
    }
    return used;
}

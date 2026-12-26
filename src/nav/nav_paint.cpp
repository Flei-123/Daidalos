// The map picture of a nav, built on its public queries only.
#include "dai_nav.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

struct Canvas {
    uint8_t *rgba;
    int width, height;
    float x0, z0, cell;

    void set(int x, int z, uint8_t r, uint8_t g, uint8_t b) {
        if (x < 0 || z < 0 || x >= width || z >= height) return;
        uint8_t *p = rgba + 4 * ((size_t)z * width + x);
        p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
    }
    int column(float x) const { return (int)std::floor((x - x0) / cell); }
    int row(float z) const { return (int)std::floor((z - z0) / cell); }
};

void line(Canvas *c, dai_vec3 a, dai_vec3 b) {
    const int ax = c->column(a.x), az = c->row(a.z), bx = c->column(b.x), bz = c->row(b.z);
    const int steps = std::max({ std::abs(bx - ax), std::abs(bz - az), 1 });
    for (int i = 0; i <= steps; ++i)
        c->set(ax + (bx - ax) * i / steps, az + (bz - az) * i / steps, 255, 210, 0);
}

}  // namespace

void dai_nav_paint(dai_nav *nav, const dai_vec3 *path, uint32_t path_count, uint8_t *rgba) {
    if (!nav || !rgba) return;
    dai_nav_stats stats{};
    dai_nav_info(nav, &stats);
    Canvas canvas{ rgba, (int)stats.columns_x, (int)stats.columns_z,
                   stats.bounds_min.x, stats.bounds_min.z, stats.cell_size };
    for (int z = 0; z < canvas.height; ++z)
        for (int x = 0; x < canvas.width; ++x) canvas.set(x, z, 0, 0, 0);
    std::vector<dai_vec3> points(stats.nodes);
    std::vector<uint8_t> blocked(stats.nodes);
    dai_nav_points(nav, points.data(), blocked.data(), stats.nodes);
    float low = 1e9f, high = -1e9f;
    for (const dai_vec3 &p : points) { low = std::min(low, p.y); high = std::max(high, p.y); }
    // Upper floors are painted over lower ones: seen from above.
    std::vector<float> top((size_t)canvas.width * canvas.height, -1e9f);
    for (size_t i = 0; i < points.size(); ++i) {
        const int x = canvas.column(points[i].x), z = canvas.row(points[i].z);
        float &seen = top[(size_t)z * canvas.width + x];
        if (points[i].y < seen) continue;
        seen = points[i].y;
        const uint8_t grey = (uint8_t)(90 + 150 * (high > low ? (points[i].y - low) / (high - low) : 0.5f));
        if (blocked[i]) canvas.set(x, z, 200, 40, 40);
        else canvas.set(x, z, grey, grey, grey);
    }
    for (uint32_t i = 0; path && i + 1 < path_count; ++i) line(&canvas, path[i], path[i + 1]);
}

#include "glow_plate.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace daigame {
namespace {

const float FACES_FRONT = 0.999f;       // z of a triangle's normal
const float WELD = 1e-4f;               // of the plate's size: vertices closer than that are one

struct Bounds {
    dai_vec3 lo, hi;
    float size() const { return std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }); }
};

Bounds bounds_of(const std::vector<dai_vec3> &points) {
    Bounds b{ points[0], points[0] };
    for (const dai_vec3 &p : points) {
        b.lo = dai_vec3{ std::min(b.lo.x, p.x), std::min(b.lo.y, p.y), std::min(b.lo.z, p.z) };
        b.hi = dai_vec3{ std::max(b.hi.x, p.x), std::max(b.hi.y, p.y), std::max(b.hi.z, p.z) };
    }
    return b;
}

bool faces_front(const dai_vec3 &a, const dai_vec3 &b, const dai_vec3 &c) {
    const float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
    const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    return nz > 0 && nz >= FACES_FRONT * std::sqrt(nx * nx + ny * ny + nz * nz);
}

// Vertices at the same place are one corner here, whatever their normals.
class Corners {
public:
    explicit Corners(float grid) : grid_(grid) {}
    uint32_t of(const dai_vec3 &p) {
        const std::pair<long, long> cell{ std::lround(p.x / grid_), std::lround(p.y / grid_) };
        const auto found = ids_.emplace(cell, (uint32_t)places_.size());
        if (found.second) places_.push_back(dai_vec2{ p.x, p.y });
        return found.first->second;
    }
    const dai_vec2 &place(uint32_t id) const { return places_[id]; }

private:
    float grid_;
    std::map<std::pair<long, long>, uint32_t> ids_;
    std::vector<dai_vec2> places_;
};

float signed_area(const std::vector<dai_vec2> &loop) {
    float twice = 0;
    for (size_t i = 0, j = loop.size() - 1; i < loop.size(); j = i++) twice += loop[j].x * loop[i].y - loop[i].x * loop[j].y;
    return twice * 0.5f;
}

// The edges only one front triangle has, as "from -> to".
std::map<uint32_t, uint32_t> border(const std::vector<dai_vec3> &points, const std::vector<uint32_t> &indices, Corners *corners) {
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const dai_vec3 &a = points[indices[i]], &b = points[indices[i + 1]], &c = points[indices[i + 2]];
        if (!faces_front(a, b, c)) continue;
        const uint32_t id[3] = { corners->of(a), corners->of(b), corners->of(c) };
        for (int k = 0; k < 3; ++k) ++edges[{ id[k], id[(k + 1) % 3] }];
    }
    std::map<uint32_t, uint32_t> next;
    for (const auto &edge : edges)
        if (!edges.count({ edge.first.second, edge.first.first })) next[edge.first.first] = edge.first.second;
    return next;
}

std::vector<dai_vec2> largest_loop(std::map<uint32_t, uint32_t> next, const Corners &corners) {
    std::vector<dai_vec2> best;
    float best_area = 0;
    while (!next.empty()) {
        std::vector<dai_vec2> loop;
        for (auto at = next.begin(); at != next.end();) {
            const uint32_t to = at->second;
            loop.push_back(corners.place(at->first));
            next.erase(at);
            at = next.find(to);
        }
        const float area = signed_area(loop);
        if (loop.size() < 3 || area <= best_area) continue;
        best_area = area;
        best.swap(loop);
    }
    return best;
}

}  // namespace

bool read_glow_plate(const std::vector<dai_vec3> &points, const std::vector<uint32_t> &indices, GlowPlate *out) {
    if (points.empty()) return false;
    const Bounds b = bounds_of(points);
    if (b.size() <= 0) return false;
    Corners corners(b.size() * WELD);
    const std::map<uint32_t, uint32_t> edges = border(points, indices, &corners);
    out->outline = largest_loop(edges, corners);
    if (out->outline.empty()) return false;
    out->middle = dai_vec3{ (b.lo.x + b.hi.x) * 0.5f, (b.lo.y + b.hi.y) * 0.5f, (b.lo.z + b.hi.z) * 0.5f };
    out->extent = std::max(b.hi.x - b.lo.x, b.hi.y - b.lo.y);
    out->area = signed_area(out->outline);
    out->depth = b.hi.z - b.lo.z;
    for (dai_vec2 &p : out->outline) p = dai_vec2{ p.x - out->middle.x, p.y - out->middle.y };
    return true;
}

}  // namespace daigame

// An outline pulled out to a block with round edges.

#include "geometry.hpp"

#include <cmath>

namespace lake {
namespace {

const float HALF_PI = 1.57079633f;
const int ROUND_STEPS = 6;

float turn(dai_vec2 a, dai_vec2 b, dai_vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

bool inside(dai_vec2 a, dai_vec2 b, dai_vec2 c, dai_vec2 p) {
    return turn(a, b, p) >= 0 && turn(b, c, p) >= 0 && turn(c, a, p) >= 0;
}

bool is_ear(const std::vector<dai_vec2> &points, const std::vector<uint32_t> &left, size_t i) {
    const size_t n = left.size();
    const uint32_t a = left[(i + n - 1) % n], b = left[i], c = left[(i + 1) % n];
    if (turn(points[a], points[b], points[c]) <= 0) return false;
    for (uint32_t p : left)
        if (p != a && p != b && p != c && inside(points[a], points[b], points[c], points[p])) return false;
    return true;
}

std::vector<uint32_t> triangulate(const std::vector<dai_vec2> &points) {
    std::vector<uint32_t> left(points.size()), out;
    for (size_t i = 0; i < left.size(); ++i) left[i] = (uint32_t)i;
    size_t at = 0, misses = 0;
    while (left.size() >= 3 && misses < left.size()) {
        const size_t n = left.size();
        at %= n;
        if (!is_ear(points, left, at)) { ++at; ++misses; continue; }
        for (size_t k : { (at + n - 1) % n, at, (at + 1) % n }) out.push_back(left[k]);
        left.erase(left.begin() + (long)at);
        misses = 0;
        at += 1;        // not twice at the same corner: that makes a fan of slivers
    }
    return out;
}

// Outwards, halfway between the two edges that meet at each point.
std::vector<dai_vec2> outward(const std::vector<dai_vec2> &points) {
    const size_t n = points.size();
    std::vector<dai_vec2> out(n);
    for (size_t i = 0; i < n; ++i) {
        const dai_vec2 before = points[(i + n - 1) % n], after = points[(i + 1) % n];
        const float x = after.y - before.y, y = before.x - after.x, length = std::fmax(std::sqrt(x * x + y * y), 1e-9f);
        out[i] = { x / length, y / length };
    }
    return out;
}

struct Builder {
    const std::vector<dai_vec2> &points;
    const std::vector<dai_vec2> normals;
    const float extent;
    Geometry g;

    // One round of the outline, moved inwards by `inset`; its normals lean by `lean` towards z.
    uint32_t ring(float inset, float z, float lean) {
        const uint32_t first = (uint32_t)g.verts.size();
        for (size_t i = 0; i < points.size(); ++i) {
            dai_vertex v = {};
            v.position = { points[i].x - normals[i].x * inset, points[i].y - normals[i].y * inset, z };
            v.normal = { normals[i].x * std::cos(lean), normals[i].y * std::cos(lean), std::sin(lean) };
            v.u = v.position.x / extent + 0.5f;
            v.v = v.position.y / extent + 0.5f;
            g.verts.push_back(v);
        }
        return first;
    }

    void join(uint32_t back, uint32_t front) {
        const uint32_t n = (uint32_t)points.size();
        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t next = (i + 1) % n;
            for (uint32_t k : { back + i, back + next, front + next, back + i, front + next, front + i }) g.idx.push_back(k);
        }
    }

    void cap(float inset, float z) {
        const uint32_t first = ring(inset, z, z > 0 ? HALF_PI : -HALF_PI);
        std::vector<dai_vec2> flat;
        for (uint32_t i = first; i < g.verts.size(); ++i) flat.push_back({ g.verts[i].position.x, g.verts[i].position.y });
        const std::vector<uint32_t> faces = triangulate(flat);
        for (size_t t = 0; t + 2 < faces.size(); t += 3)
            for (int k : { 0, z > 0 ? 1 : 2, z > 0 ? 2 : 1 }) g.idx.push_back(first + faces[t + (size_t)k]);
    }
};

} // namespace

Geometry rounded_block(const std::vector<dai_vec2> &outline, float depth, float bevel, float extent) {
    Builder b{ outline, outward(outline), extent, {} };
    uint32_t last = 0;
    for (int side : { -1, 1 })
        for (int step = 0; step <= ROUND_STEPS; ++step) {
            const float lean = HALF_PI * (side < 0 ? step - ROUND_STEPS : step) / ROUND_STEPS;
            const uint32_t ring = b.ring(bevel * (1 - std::cos(lean)), side * (depth / 2 - bevel) + bevel * std::sin(lean), lean);
            if (side > 0 || step > 0) b.join(last, ring);
            last = ring;
        }
    b.cap(bevel, depth / 2);
    b.cap(bevel, -depth / 2);
    return b.g;
}

} // namespace lake

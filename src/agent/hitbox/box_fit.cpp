// Voxelize, fill what is enclosed, cover the solid cells with maximal boxes,
// then merge neighbours as long as hardly any empty room is added.
#include "box_fit.hpp"

#include <algorithm>
#include <cmath>

namespace daihitbox {
namespace {

const int MAX_CELLS_PER_AXIS = 96;
const float MIN_CELL = 0.01f;
// Share of empty room a merged box may contain.
const float MERGE_SLACK = 0.12f;
// Cells a box must add on its own, else it only repeats its neighbours.
const int MIN_NEW_CELLS = 2;
// More candidates than this cannot be merged in reasonable time: coarsen first.
const size_t MOST_CANDIDATES = 4 * MAX_BOXES;
// How much of its bounding box a disc and a ball fill, and how close a count must come.
const float DISC_FILL = 0.785f, BALL_FILL = 0.524f, ROUND_MATCH = 0.06f;
const int MIN_ROUND_CELLS = 6;

struct Cells {
    int n[3] = { 1, 1, 1 };
    float lo[3] = { 0, 0, 0 }, size[3] = { 1, 1, 1 };
    std::vector<uint8_t> solid;
    std::vector<int> sums;             // solid cells below each corner
    size_t at(int x, int y, int z) const { return (size_t)x + (size_t)n[0] * ((size_t)y + (size_t)n[1] * (size_t)z); }
};

struct Box { int lo[3], hi[3]; };   // cells, hi exclusive

long volume(const Box &b) { return (long)(b.hi[0] - b.lo[0]) * (b.hi[1] - b.lo[1]) * (b.hi[2] - b.lo[2]); }

void axes(dai_vec3 v, float out[3]) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }

Cells grid_for(const std::vector<Triangle> &triangles, float tolerance) {
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    for (const Triangle &t : triangles)
        for (const dai_vec3 *p : { &t.a, &t.b, &t.c }) {
            float v[3];
            axes(*p, v);
            for (int k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], v[k]); hi[k] = std::max(hi[k], v[k]); }
        }
    Cells g;
    for (int k = 0; k < 3; ++k) {
        const float span = std::max(hi[k] - lo[k], MIN_CELL);
        g.n[k] = std::clamp((int)std::ceil(span / std::max(tolerance, MIN_CELL)), 1, MAX_CELLS_PER_AXIS);
        g.lo[k] = lo[k];
        g.size[k] = span / (float)g.n[k];
    }
    g.solid.assign((size_t)g.n[0] * g.n[1] * g.n[2], 0);
    return g;
}

int cell_of(const Cells &g, float v, int k) {
    return std::clamp((int)std::floor((v - g.lo[k]) / g.size[k]), 0, g.n[k] - 1);
}

// Sampled finer than a cell, so a surface leaves no gaps the flood could enter.
void mark_surface(Cells *g, const Triangle &t) {
    float a[3], b[3], c[3];
    axes(t.a, a); axes(t.b, b); axes(t.c, c);
    float steps_needed = 1;
    for (int k = 0; k < 3; ++k) {
        const float longest = std::max({ std::fabs(b[k] - a[k]), std::fabs(c[k] - a[k]), std::fabs(c[k] - b[k]) });
        steps_needed = std::max(steps_needed, 2 * longest / g->size[k]);
    }
    const int steps = std::min((int)std::ceil(steps_needed), 4 * MAX_CELLS_PER_AXIS);
    for (int i = 0; i <= steps; ++i)
        for (int j = 0; i + j <= steps; ++j) {
            const float u = (float)i / steps, v = (float)j / steps;
            int cell[3];
            // Pulled a hair inward, or a face on a cell border would grow the box by a cell.
            for (int k = 0; k < 3; ++k) {
                const float p = a[k] + (b[k] - a[k]) * u + (c[k] - a[k]) * v;
                const float middle = g->lo[k] + g->size[k] * g->n[k] * 0.5f;
                cell[k] = cell_of(*g, p + (p > middle ? -1e-4f : 1e-4f), k);
            }
            g->solid[g->at(cell[0], cell[1], cell[2])] = 1;
        }
}

// Everything the outside cannot reach is solid.
void fill_inside(Cells *g) {
    std::vector<uint8_t> outside(g->solid.size(), 0);
    std::vector<int> open;
    const auto visit = [&](int x, int y, int z) {
        if (x < 0 || y < 0 || z < 0 || x >= g->n[0] || y >= g->n[1] || z >= g->n[2]) return;
        const size_t i = g->at(x, y, z);
        if (g->solid[i] || outside[i]) return;
        outside[i] = 1;
        open.insert(open.end(), { x, y, z });
    };
    for (int z = 0; z < g->n[2]; ++z)
        for (int y = 0; y < g->n[1]; ++y)
            for (int x = 0; x < g->n[0]; ++x)
                if (!x || !y || !z || x == g->n[0] - 1 || y == g->n[1] - 1 || z == g->n[2] - 1) visit(x, y, z);
    while (!open.empty()) {
        const int z = open.back(); open.pop_back();
        const int y = open.back(); open.pop_back();
        const int x = open.back(); open.pop_back();
        visit(x - 1, y, z); visit(x + 1, y, z); visit(x, y - 1, z);
        visit(x, y + 1, z); visit(x, y, z - 1); visit(x, y, z + 1);
    }
    for (size_t i = 0; i < outside.size(); ++i) g->solid[i] = !outside[i];
}

void count_cells(Cells *g) {
    const size_t wide = g->n[0] + 1, high = g->n[1] + 1;
    g->sums.assign(wide * high * (g->n[2] + 1), 0);
    const auto sum = [&](int x, int y, int z) -> int & { return g->sums[x + wide * (y + high * z)]; };
    for (int z = 1; z <= g->n[2]; ++z)
        for (int y = 1; y <= g->n[1]; ++y)
            for (int x = 1; x <= g->n[0]; ++x)
                sum(x, y, z) = g->solid[g->at(x - 1, y - 1, z - 1)] + sum(x - 1, y, z) + sum(x, y - 1, z) +
                               sum(x, y, z - 1) - sum(x - 1, y - 1, z) - sum(x - 1, y, z - 1) - sum(x, y - 1, z - 1) +
                               sum(x - 1, y - 1, z - 1);
}

long solid_in(const Cells &g, const Box &b) {
    const size_t wide = g.n[0] + 1, high = g.n[1] + 1;
    const auto sum = [&](int x, int y, int z) -> long { return g.sums[x + wide * (y + high * z)]; };
    const int x0 = b.lo[0], y0 = b.lo[1], z0 = b.lo[2], x1 = b.hi[0], y1 = b.hi[1], z1 = b.hi[2];
    return sum(x1, y1, z1) - sum(x0, y1, z1) - sum(x1, y0, z1) - sum(x1, y1, z0) + sum(x0, y0, z1) +
           sum(x0, y1, z0) + sum(x1, y0, z0) - sum(x0, y0, z0);
}

// The largest solid box around a seed, grown one slab at a time.
Box grow(const Cells &g, int x, int y, int z) {
    Box b{ { x, y, z }, { x + 1, y + 1, z + 1 } };
    for (bool grew = true; grew;) {
        grew = false;
        for (int k = 0; k < 3; ++k)
            for (int side = 0; side < 2; ++side) {
                Box slab = b;
                if (side ? b.hi[k] >= g.n[k] : b.lo[k] <= 0) continue;
                slab.lo[k] = side ? b.hi[k] : b.lo[k] - 1;
                slab.hi[k] = slab.lo[k] + 1;
                if (solid_in(g, slab) != volume(slab)) continue;
                (side ? b.hi[k] : b.lo[k]) += side ? 1 : -1;
                grew = true;
            }
    }
    return b;
}

int count_new(const Cells &g, const std::vector<uint8_t> &covered, const Box &b, std::vector<uint8_t> *mark) {
    int fresh = 0;
    for (int z = b.lo[2]; z < b.hi[2]; ++z)
        for (int y = b.lo[1]; y < b.hi[1]; ++y)
            for (int x = b.lo[0]; x < b.hi[0]; ++x) {
                fresh += !covered[g.at(x, y, z)];
                if (mark) (*mark)[g.at(x, y, z)] = 1;
            }
    return fresh;
}

std::vector<Box> cover(const Cells &g) {
    std::vector<Box> candidates;
    std::vector<uint8_t> seen(g.solid.size(), 0);
    for (int z = 0; z < g.n[2]; ++z)
        for (int y = 0; y < g.n[1]; ++y)
            for (int x = 0; x < g.n[0]; ++x) {
                if (!g.solid[g.at(x, y, z)] || seen[g.at(x, y, z)]) continue;
                candidates.push_back(grow(g, x, y, z));
                count_new(g, seen, candidates.back(), &seen);
            }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Box &a, const Box &b) { return volume(a) > volume(b); });
    std::vector<Box> chosen;
    std::vector<uint8_t> covered(g.solid.size(), 0);
    for (const Box &b : candidates) {
        if (count_new(g, covered, b, nullptr) < MIN_NEW_CELLS && !chosen.empty()) continue;
        count_new(g, covered, b, &covered);
        chosen.push_back(b);
    }
    return chosen;
}

Box around(const Box &a, const Box &b) {
    Box u;
    for (int k = 0; k < 3; ++k) { u.lo[k] = std::min(a.lo[k], b.lo[k]); u.hi[k] = std::max(a.hi[k], b.hi[k]); }
    return u;
}

float empty_share(const Cells &g, const Box &b) { return 1 - (float)solid_in(g, b) / (float)volume(b); }

// Cheapest pair first, until nothing fits the slack; then until the count does.
void merge(const Cells &g, std::vector<Box> *boxes) {
    while (boxes->size() > 1) {
        float best = 2;
        size_t first = 0, second = 0;
        for (size_t i = 0; i < boxes->size() && best > 0; ++i)
            for (size_t j = i + 1; j < boxes->size(); ++j) {
                const float share = empty_share(g, around((*boxes)[i], (*boxes)[j]));
                if (share < best) { best = share; first = i; second = j; }
            }
        if (best > MERGE_SLACK && (int)boxes->size() <= MAX_BOXES) return;
        (*boxes)[first] = around((*boxes)[first], (*boxes)[second]);
        boxes->erase(boxes->begin() + (long)second);
    }
}

dai_compound_part part_of(const Cells &g, const Box &b) {
    dai_compound_part p{};
    p.shape = DAI_SHAPE_BOX;
    p.rotation = { 0, 0, 0, 1 };
    float half[3], mid[3];
    for (int k = 0; k < 3; ++k) {
        half[k] = (b.hi[k] - b.lo[k]) * g.size[k] * 0.5f;
        mid[k] = g.lo[k] + b.lo[k] * g.size[k] + half[k];
    }
    p.half_extent = { half[0], half[1], half[2] };
    p.offset = { mid[0], mid[1], mid[2] };
    return p;
}

// One shape for the whole thing when it is a ball or stands round like a barrel.
bool round_shape(const Cells &g, dai_compound_part *out) {
    if (g.n[0] < MIN_ROUND_CELLS || g.n[2] < MIN_ROUND_CELLS) return false;
    const float wide = g.n[0] * g.size[0], deep = g.n[2] * g.size[2], tall = g.n[1] * g.size[1];
    if (std::fabs(wide - deep) > 0.1f * std::max(wide, deep)) return false;
    long solid = 0;
    for (uint8_t s : g.solid) solid += s;
    const float fill = (float)solid / (float)g.solid.size();
    const Box whole{ { 0, 0, 0 }, { g.n[0], g.n[1], g.n[2] } };
    *out = part_of(g, whole);
    const float radius = (wide + deep) * 0.25f;
    if (std::fabs(fill - BALL_FILL) < ROUND_MATCH && std::fabs(tall - wide) < 0.15f * wide) {
        out->shape = DAI_SHAPE_SPHERE;
        out->half_extent = { radius, radius, radius };
        return true;
    }
    if (std::fabs(fill - DISC_FILL) >= ROUND_MATCH) return false;
    out->shape = DAI_SHAPE_CYLINDER;
    out->half_extent = { radius, tall * 0.5f, radius };
    return true;
}

}  // namespace

std::vector<dai_compound_part> fit(const std::vector<Triangle> &triangles, float tolerance) {
    if (triangles.empty()) return {};
    for (;; tolerance *= 1.5f) {
        Cells g = grid_for(triangles, tolerance);
        for (const Triangle &t : triangles) mark_surface(&g, t);
        fill_inside(&g);
        count_cells(&g);
        dai_compound_part round;
        if (round_shape(g, &round)) return { round };
        std::vector<Box> boxes = cover(g);
        if (boxes.size() > MOST_CANDIDATES) continue;
        merge(g, &boxes);
        std::stable_sort(boxes.begin(), boxes.end(), [](const Box &a, const Box &b) { return volume(a) > volume(b); });
        std::vector<dai_compound_part> parts;
        parts.reserve(boxes.size());
        for (const Box &b : boxes) parts.push_back(part_of(g, b));
        return parts;
    }
}

}  // namespace daihitbox

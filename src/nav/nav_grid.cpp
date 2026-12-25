// Spans from geometry, nodes from spans, then the margin the agent needs.
#include "nav_grid.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>

namespace dainav {
namespace {

const int MAX_COLUMNS = 4 * 1000 * 1000;
const float TERRAIN_SKIN = 1.0f;        // metres of ground under the terrain's surface
const float SAME_TOP = 0.05f;
const int STRAIGHT = 10, DIAGONAL = 14; // chamfer distances in tenths of a cell

struct Span {
    float low, high;
    bool walkable, sloped;
    int next;
};

// One sorted, non overlapping list of solid spans per column, in a shared pool.
struct Spans {
    std::vector<int> head;
    std::vector<Span> pool;

    explicit Spans(size_t columns) : head(columns, -1) {}

    void add(int column, Span s) {
        int before = -1, at = head[column];
        while (at >= 0 && pool[at].high < s.low) { before = at; at = pool[at].next; }
        // Everything that touches the new span becomes part of it.
        while (at >= 0 && pool[at].low <= s.high) {
            const Span &old = pool[at];
            if (std::fabs(old.high - s.high) <= SAME_TOP) {
                s.walkable = s.walkable || old.walkable;
                s.sloped = s.sloped && old.sloped;
            } else if (old.high > s.high) {
                s.walkable = old.walkable;
                s.sloped = old.sloped;
            }
            s.low = std::min(s.low, old.low);
            s.high = std::max(s.high, old.high);
            at = old.next;
        }
        s.next = at;
        const int index = (int)pool.size();
        pool.push_back(s);
        if (before < 0) head[column] = index;
        else pool[before].next = index;
    }
};

float terrain_height(const Terrain &t, float x, float z) {
    const float fx = std::clamp((x - t.origin.x) / t.spacing, 0.0f, (float)(t.samples - 1));
    const float fz = std::clamp((z - t.origin.z) / t.spacing, 0.0f, (float)(t.samples - 1));
    const int ix = std::min((int)fx, t.samples - 2), iz = std::min((int)fz, t.samples - 2);
    const float u = fx - ix, v = fz - iz;
    auto h = [&](int i, int j) { return t.heights[(size_t)j * t.samples + i]; };
    return t.origin.y + (h(ix, iz) * (1 - u) + h(ix + 1, iz) * u) * (1 - v) +
           (h(ix, iz + 1) * (1 - u) + h(ix + 1, iz + 1) * u) * v;
}

void add_terrain(const Terrain &t, const Frame &f, float min_level, Spans *spans) {
    if (!t.heights) return;
    const float side = t.spacing * (t.samples - 1);
    for (int z = 0; z < f.nz; ++z)
        for (int x = 0; x < f.nx; ++x) {
            const float cx = f.x0 + (x + 0.5f) * f.cell, cz = f.z0 + (z + 0.5f) * f.cell;
            if (cx < t.origin.x || cz < t.origin.z || cx > t.origin.x + side || cz > t.origin.z + side) continue;
            const float h = f.cell * 0.5f;
            const float east = terrain_height(t, cx + h, cz), west = terrain_height(t, cx - h, cz);
            const float south = terrain_height(t, cx, cz + h), north = terrain_height(t, cx, cz - h);
            const float top = terrain_height(t, cx, cz);
            const float dx = (east - west) / f.cell, dz = (south - north) / f.cell;
            const float level = 1.0f / std::sqrt(1.0f + dx * dx + dz * dz);
            spans->add(f.column(x, z), { top - TERRAIN_SKIN, top, level >= min_level, level < 0.995f, -1 });
        }
}

void add_nodes(const dai_nav_settings &s, const Spans &spans, float floor_y, float top_y, Grid *grid) {
    const size_t columns = (size_t)grid->frame.nx * grid->frame.nz;
    grid->first.assign(columns + 1, 0);
    for (size_t c = 0; c < columns; ++c) {
        grid->first[c] = (uint32_t)grid->nodes.size();
        for (int i = spans.head[c]; i >= 0; i = spans.pool[i].next) {
            const Span &span = spans.pool[i];
            const int above = span.next;
            if (!span.walkable || span.high < floor_y || span.high > top_y) continue;
            if (above >= 0 && spans.pool[above].low - span.high < s.agent_height) continue;
            Node n;
            n.column = (int32_t)c;
            n.height = millimetres(span.high);
            if (above >= 0) n.ceiling = millimetres(spans.pool[above].low);
            n.sloped = span.sloped;
            std::fill(n.link, n.link + DIRECTIONS, NO_NODE);
            grid->nodes.push_back(n);
        }
    }
    grid->first[columns] = (uint32_t)grid->nodes.size();
}

// The neighbour in one direction that can be walked to, the closest in height.
int neighbour(const dai_nav_settings &s, const Grid &g, const Node &from, int direction) {
    const int x = from.column % g.frame.nx + STEP_X[direction], z = from.column / g.frame.nx + STEP_Z[direction];
    if (!g.frame.inside(x, z)) return NO_NODE;
    const int column = g.frame.column(x, z);
    const float run = g.frame.cell * (direction < 4 ? 1.0f : 1.4142f);
    const float rise = std::tan(s.max_slope_deg * 3.14159265f / 180.0f) * run * 1.1f;
    int best = NO_NODE, best_gap = INT32_MAX;
    for (uint32_t i = g.first[column]; i < g.first[column + 1]; ++i) {
        const Node &to = g.nodes[i];
        const int gap = std::abs(to.height - from.height);
        const bool ramp = (from.sloped || to.sloped) && gap <= millimetres(rise);
        if (gap > millimetres(s.max_step) && !ramp) continue;
        if (std::min(from.ceiling, to.ceiling) - (int64_t)std::max(from.height, to.height) <
            millimetres(s.agent_height)) continue;
        if (gap < best_gap) { best = (int)i; best_gap = gap; }
    }
    return best;
}

void link_nodes(const dai_nav_settings &s, Grid *g) {
    for (Node &n : g->nodes)
        for (int d = 0; d < 4; ++d) n.link[d] = neighbour(s, *g, n, d);
    // Diagonals only where both ways around the corner exist: no cutting it.
    for (Node &n : g->nodes)
        for (int d = 4; d < DIRECTIONS; ++d) {
            const int along_x = STEP_X[d] > 0 ? 0 : 1, along_z = STEP_Z[d] > 0 ? 2 : 3;
            if (n.link[along_x] == NO_NODE || n.link[along_z] == NO_NODE) continue;
            if (g->nodes[n.link[along_x]].link[along_z] == NO_NODE ||
                g->nodes[n.link[along_z]].link[along_x] == NO_NODE) continue;
            n.link[d] = neighbour(s, *g, n, d);
        }
}

// Distance of every node from the nearest wall or ledge, in tenths of a cell.
std::vector<int> edge_distance(const Grid &g) {
    std::vector<int> distance(g.nodes.size(), INT32_MAX);
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<std::pair<int, int>>> open;
    for (size_t i = 0; i < g.nodes.size(); ++i)
        for (int d = 0; d < 4; ++d)
            if (g.nodes[i].link[d] == NO_NODE) {
                distance[i] = STRAIGHT / 2;     // the edge is half a cell from the centre
                open.push({ distance[i], (int)i });
                break;
            }
    while (!open.empty()) {
        const auto [at, node] = open.top();
        open.pop();
        if (at > distance[node]) continue;
        for (int d = 0; d < DIRECTIONS; ++d) {
            const int next = g.nodes[node].link[d];
            const int further = at + (d < 4 ? STRAIGHT : DIAGONAL);
            if (next == NO_NODE || further >= distance[next]) continue;
            distance[next] = further;
            open.push({ further, next });
        }
    }
    return distance;
}

// Drops what is closer to an edge than the agent is wide.
void erode(float radius, Grid *g) {
    const std::vector<int> distance = edge_distance(*g);
    const int needed = (int)(radius / g->frame.cell * STRAIGHT);
    std::vector<int> moved(g->nodes.size(), NO_NODE);
    std::vector<Node> kept;
    std::vector<uint32_t> first(g->first.size(), 0);
    for (size_t column = 0; column + 1 < g->first.size(); ++column) {
        first[column] = (uint32_t)kept.size();
        for (uint32_t i = g->first[column]; i < g->first[column + 1]; ++i) {
            if (distance[i] < needed) continue;
            moved[i] = (int)kept.size();
            kept.push_back(g->nodes[i]);
        }
    }
    first.back() = (uint32_t)kept.size();
    for (Node &n : kept)
        for (int &link : n.link)
            if (link != NO_NODE) link = moved[link];
    g->nodes.swap(kept);
    g->first.swap(first);
}

}  // namespace

dai_vec3 Grid::point(int node) const {
    const Node &n = nodes[node];
    return { frame.x0 + (n.column % frame.nx + 0.5f) * frame.cell, n.height / 1000.0f,
             frame.z0 + (n.column / frame.nx + 0.5f) * frame.cell };
}

Frame frame_for(const dai_nav_settings &s, const std::vector<Solid> &solids, const Terrain &terrain,
                float *floor_y, float *top_y) {
    dai_vec3 lo{ 1e9f, 1e9f, 1e9f }, hi{ -1e9f, -1e9f, -1e9f };
    auto take = [&](dai_vec3 p) {
        lo = { std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z) };
        hi = { std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z) };
    };
    const bool bounded = s.bounds_min.x < s.bounds_max.x;
    if (bounded) {
        take(s.bounds_min);
        take(s.bounds_max);
    } else {
        for (const Solid &solid : solids)
            for (const dai_vec3 &p : solid.triangles) take(p);
        if (terrain.heights) {
            const float side = terrain.spacing * (terrain.samples - 1);
            take(terrain.origin);
            take({ terrain.origin.x + side, terrain.origin.y, terrain.origin.z + side });
        }
    }
    Frame f;
    f.cell = s.cell_size;
    const bool limited = s.bounds_min.y < s.bounds_max.y;      // heights count on their own
    *floor_y = limited ? s.bounds_min.y : -1e9f;
    *top_y = limited ? s.bounds_max.y : 1e9f;
    if (lo.x > hi.x) return f;
    const float width = hi.x - lo.x, depth = hi.z - lo.z;
    // A huge area gets coarser cells instead of running out of memory.
    f.cell = std::max(f.cell, std::sqrt(width * depth / MAX_COLUMNS));
    f.x0 = std::floor(lo.x / f.cell) * f.cell;
    f.z0 = std::floor(lo.z / f.cell) * f.cell;
    f.nx = std::max(1, (int)std::ceil((hi.x - f.x0) / f.cell));
    f.nz = std::max(1, (int)std::ceil((hi.z - f.z0) / f.cell));
    return f;
}

Grid build_grid(const dai_nav_settings &s, const std::vector<Solid> &solids, const Terrain &terrain) {
    Grid grid;
    float floor_y = 0, top_y = 0;
    grid.frame = frame_for(s, solids, terrain, &floor_y, &top_y);
    Spans spans((size_t)grid.frame.nx * grid.frame.nz);
    const float min_level = std::cos(s.max_slope_deg * 3.14159265f / 180.0f) - 0.001f;
    add_terrain(terrain, grid.frame, min_level, &spans);
    for (const Solid &solid : solids)
        rasterize(solid, grid.frame, [&](int column, float low, float high, float level) {
            spans.add(column, { low, high, level >= min_level, level < 0.995f, -1 });
        });
    add_nodes(s, spans, floor_y, top_y, &grid);
    link_nodes(s, &grid);
    erode(s.agent_radius, &grid);
    return grid;
}

}  // namespace dainav

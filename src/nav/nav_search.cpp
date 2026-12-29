// A* over grid nodes with integer costs, so every platform picks the same way.
#include "nav_search.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <queue>

namespace dainav {
namespace {

const int STRAIGHT = 100, DIAGONAL = 141;

struct Place { int x, z, height; };     // cells and mm

Place place_of(const Grid &g, int node) {
    const Node &n = g.nodes[node];
    return { n.column % g.frame.nx, n.column / g.frame.nx, n.height };
}

// Octile distance in cells plus the height difference.
int estimate(const Place &from, const Place &to) {
    const int dx = std::abs(from.x - to.x), dz = std::abs(from.z - to.z);
    return STRAIGHT * std::max(dx, dz) + (DIAGONAL - STRAIGHT) * std::min(dx, dz) +
           std::abs(from.height - to.height) / 10;
}

// Every cell the straight line between two nodes' centres passes through must be
// reachable along links, ending at the target's floor.
bool walks_straight(const Grid &g, const std::vector<uint8_t> &blocked, int from, int to) {
    const int w = g.frame.nx;
    const int dx = g.nodes[to].column % w - g.nodes[from].column % w;
    const int dz = g.nodes[to].column / w - g.nodes[from].column / w;
    const int count_x = std::abs(dx), count_z = std::abs(dz);
    int node = from;
    for (int ix = 0, iz = 0; ix < count_x || iz < count_z;) {
        // Which border the line crosses next; 0: exactly through a corner.
        const int side = (1 + 2 * ix) * count_z - (1 + 2 * iz) * count_x;
        int direction;
        if (side == 0) { direction = dx > 0 ? (dz > 0 ? 4 : 5) : (dz > 0 ? 6 : 7); ++ix; ++iz; }
        else if (side < 0) { direction = dx > 0 ? 0 : 1; ++ix; }
        else { direction = dz > 0 ? 2 : 3; ++iz; }
        node = g.nodes[node].link[direction];
        if (node == NO_NODE || blocked[node]) return false;
    }
    return node == to;
}

}  // namespace

int nearest_node(const Grid &g, const std::vector<uint8_t> *blocked, dai_vec3 p, float max_step, float reach) {
    if (g.nodes.empty()) return NO_NODE;
    const int cx = g.frame.cell_x(p.x), cz = g.frame.cell_z(p.z);
    const int radius = (int)std::ceil(reach / g.frame.cell);
    int best = NO_NODE;
    float best_score = 1e30f;
    for (int z = cz - radius; z <= cz + radius; ++z)
        for (int x = cx - radius; x <= cx + radius; ++x) {
            if (!g.frame.inside(x, z)) continue;
            const int column = g.frame.column(x, z);
            for (uint32_t i = g.first[column]; i < g.first[column + 1]; ++i) {
                const dai_vec3 at = g.point((int)i);
                if ((blocked && (*blocked)[i]) || at.y > p.y + max_step) continue;
                const float flat = std::hypot(at.x - p.x, at.z - p.z);
                const float score = flat + 0.5f * (p.y - at.y > 0 ? p.y - at.y : at.y - p.y);
                if (flat <= reach && score < best_score) { best = (int)i; best_score = score; }
            }
        }
    return best;
}

void SearchMemory::begin(size_t nodes) {
    if (entries.size() != nodes || search == UINT32_MAX) {
        entries.assign(nodes, Entry());
        search = 0;
    }
    ++search;
}

Route find_route(const Grid &g, const std::vector<uint8_t> &blocked, int start, int goal,
                 SearchMemory *memory, const Edges *edges) {
    // (estimate through the node, estimate to the goal, node): ties are settled
    // by those numbers alone.
    struct Open {
        int total, left, node;
        bool operator>(const Open &o) const {
            if (total != o.total) return total > o.total;
            if (left != o.left) return left > o.left;
            return node > o.node;
        }
    };
    SearchMemory &m = *memory;
    m.begin(g.nodes.size());
    std::priority_queue<Open, std::vector<Open>, std::greater<Open>> open;
    m.entries[start] = { m.search, 0, NO_NODE };
    const Place target = place_of(g, goal);
    int closest = start, closest_left = estimate(place_of(g, start), target);
    open.push({ closest_left, closest_left, start });
    while (!open.empty()) {
        const Open at = open.top();
        open.pop();
        const int so_far = m.cost(at.node);
        if (at.total - at.left > so_far) continue;
        if (at.left < closest_left) { closest = at.node; closest_left = at.left; }
        if (at.node == goal) break;
        const Node &n = g.nodes[at.node];
        const Place here = place_of(g, at.node);
        for (int d = 0; d < DIRECTIONS; ++d) {
            const int next = n.link[d];
            if (next == NO_NODE || blocked[next]) continue;
            const Place there{ here.x + STEP_X[d], here.z + STEP_Z[d], g.nodes[next].height };
            const int step = so_far + (d < 4 ? STRAIGHT : DIAGONAL) + std::abs(there.height - here.height) / 10;
            if (step >= m.cost(next)) continue;
            m.entries[next] = { m.search, step, at.node };
            const int left = estimate(there, target);
            open.push({ step + left, left, next });
        }
        if (!edges) continue;
        for (auto [it, end] = edges->equal_range(at.node); it != end; ++it) {
            const Edge &edge = it->second;
            const int step = so_far + edge.cost;
            if (blocked[edge.next] || step >= m.cost(edge.next)) continue;
            m.entries[edge.next] = { m.search, step, at.node, edge.link };
            const int left = estimate(place_of(g, edge.next), target);
            open.push({ step + left, left, edge.next });
        }
    }
    Route route;
    route.complete = m.cost(goal) != INT32_MAX;
    for (int node = route.complete ? goal : closest; node != NO_NODE; node = m.entries[node].parent)
    {
        route.nodes.push_back(node);
        route.via.push_back(m.entries[node].via);
    }
    std::reverse(route.nodes.begin(), route.nodes.end());
    std::reverse(route.via.begin(), route.via.end());
    return route;
}

void mark_out_of_reach(const Grid &g, const std::vector<uint8_t> &blocked, int start, std::vector<uint8_t> *out_of_reach) {
    out_of_reach->assign(g.nodes.size(), 1);
    std::vector<int> open{ start };
    (*out_of_reach)[start] = 0;
    while (!open.empty()) {
        const Node &n = g.nodes[open.back()];
        open.pop_back();
        for (int next : n.link) {
            if (next == NO_NODE || blocked[next] || !(*out_of_reach)[next]) continue;
            (*out_of_reach)[next] = 0;
            open.push_back(next);
        }
    }
}

std::vector<int> straighten(const Grid &g, const std::vector<uint8_t> &blocked, const std::vector<int> &nodes) {
    if (nodes.size() < 3) return nodes;
    std::vector<int> corners{ nodes.front() };
    size_t anchor = 0;
    for (size_t i = 2; i < nodes.size(); ++i) {
        if (walks_straight(g, blocked, nodes[anchor], nodes[i])) continue;
        anchor = i - 1;
        corners.push_back(nodes[anchor]);
    }
    corners.push_back(nodes.back());
    return corners;
}

}  // namespace dainav

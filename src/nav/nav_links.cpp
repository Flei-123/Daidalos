#include "nav_links.hpp"

#include "way_kinds.hpp"

#include <cmath>

namespace dainav {
namespace {

const float SNAP_REACH = 2.0f;
const int COST_PER_CELL = 100;      // of nav_search.cpp's straight step

int node_at(const dai_nav &nav, dai_vec3 p) {
    return nearest_node(nav.grid, &nav.blocked, p, nav.settings.max_step, SNAP_REACH);
}

bool fits(const dai_nav_link &link, const dai_nav_agent &agent) {
    if (link.kind >= (uint32_t)kWayKindCount || !(agent.can & (1u << link.kind))) return false;
    return !(link.height > 0 && agent.height > link.height);
}

}  // namespace

Edges link_edges(const dai_nav &nav, const dai_nav_agent *agent) {
    Edges edges;
    if (!agent) return edges;
    for (const dai_nav_link &link : nav.links) {
        if (!fits(link, *agent)) continue;
        const int a = node_at(nav, link.from), b = node_at(nav, link.to);
        if (a == NO_NODE || b == NO_NODE || a == b) continue;
        const int cost = (int)(link.length * kWayKinds[link.kind].cost / nav.grid.frame.cell) * COST_PER_CELL;
        edges.insert({ a, { b, cost, (int)link.id } });
        if (!link.one_way) edges.insert({ b, { a, cost, -(int)link.id } });
    }
    return edges;
}

std::vector<dai_nav_step> steps_of(const dai_nav &nav, const Route &route) {
    std::vector<dai_nav_step> way;
    std::vector<int> run;
    auto walk = [&] {
        const std::vector<int> corners = straighten(nav.grid, nav.blocked, run);
        // The first node of a run is where the walker already is.
        for (size_t i = 1; i < corners.size(); ++i) way.push_back({ nav.grid.point(corners[i]), 0 });
    };
    for (size_t i = 0; i < route.nodes.size(); ++i) {
        if (!route.via[i]) { run.push_back(route.nodes[i]); continue; }
        walk();
        const bool standing_there = run.size() < 2;
        if (standing_there) way.push_back({ nav.grid.point(route.nodes[i - 1]), 0 });
        way.push_back({ nav.grid.point(route.nodes[i]), route.via[i] });
        run.assign(1, route.nodes[i]);
    }
    walk();
    return way;
}

void end_at(const Grid &grid, int goal, dai_vec3 to, std::vector<dai_nav_step> *way) {
    const dai_vec3 end = grid.point(goal);
    const float cell = grid.frame.cell;
    if (std::abs(to.x - end.x) <= cell && std::abs(to.z - end.z) <= cell) {
        if (!way->empty() && !way->back().link) way->pop_back();
        way->push_back({ { to.x, end.y, to.z }, 0 });
    } else if (way->empty()) {
        way->push_back({ end, 0 });
    }
}

}  // namespace dainav

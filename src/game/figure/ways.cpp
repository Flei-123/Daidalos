#include "ways.hpp"

#include "../game.hpp"
#include "../game_state.hpp"
#include "../power/game_power.hpp"

#include "nav/way_kinds.hpp"
#include "dai_query.h"
#include "dai_vecmath.hpp"

#include <cmath>
#include <cstdio>

namespace daigame {
namespace {

// Feet are asked about from a bit above the ground they stand on.
const float FLOOR_PROBE_UP = 0.3f;
const float FLOOR_PROBE_DOWN = 1.6f;
const size_t MAX_STEPS = 256;

float length_of(const std::vector<dai_vec3> &points) {
    float length = 0;
    for (size_t i = 1; i < points.size(); ++i) {
        const dai_vec3 a = points[i - 1], b = points[i];
        length += std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
    }
    return length;
}

bool powered_lift(const dai_node_desc &record) {
    if (!record.way_lift[0]) return true;
    const dai_node lift = dai_doc_find(state().doc, record.way_lift);
    return !lift || node_powered(lift);
}

}  // namespace

std::vector<dai_vec3> way_points(dai_node node, const dai_node_desc &record) {
    dai_vec3 origin{}, scale{ 1, 1, 1 };
    dai_quat turn{ 0, 0, 0, 1 };
    dai_doc_world_transform(state().doc, node, &origin, &turn, &scale);
    std::vector<dai_vec3> points;
    const char *at = record.way_points;
    dai_vec3 p{};
    for (int used = 0; std::sscanf(at, " %f %f %f%n", &p.x, &p.y, &p.z, &used) == 3;) {
        const dai_vec3 r = daimath::rotate(turn, p);
        points.push_back({ origin.x + r.x, origin.y + r.y, origin.z + r.z });
        at += used;
        while (*at == ',' || *at == ' ') ++at;
    }
    return points;
}

void update_way_links(dai_nav *nav) {
    const uint32_t count = dai_doc_nodes(state().doc, nullptr, 0);
    std::vector<dai_node> nodes(count);
    if (count) dai_doc_nodes(state().doc, nodes.data(), count);
    std::vector<dai_nav_link> links;
    for (dai_node node : nodes) {
        const dai_node_desc *found = dai_doc_peek(state().doc, node);
        if (!found || !found->way_kind[0]) continue;
        const dai_node_desc &record = *found;
        const int kind = dainav::way_kind(record.way_kind);
        const std::vector<dai_vec3> points = way_points(node, record);
        if (kind < 0 || points.size() < 2 || !powered_lift(record)) continue;
        links.push_back({ points.front(), points.back(), length_of(points), (uint32_t)kind,
                          record.way_height, (uint32_t)node, record.way_oneway });
    }
    dai_nav_set_links(nav, links.data(), (uint32_t)links.size());
}

dai_node floor_under(dai_vec3 point, dai_node ignore) {
    std::vector<dai_body> ignored;
    if (ignore) bodies_under(ignore, &ignored);
    const dai_ray_filter filter{ ignored.data(), (uint32_t)ignored.size(), 1 };
    dai_ray_hit hit{};
    const dai_vec3 from{ point.x, point.y + FLOOR_PROBE_UP, point.z };
    if (!dai_raycast_filtered(state().world, from, { 0, -1, 0 }, FLOOR_PROBE_DOWN, &filter, &hit) || !hit.body)
        return 0;
    dai_body_info info{};
    if (!dai_body_get_info(state().world, hit.body, &info) || info.motion != DAI_KINEMATIC) return 0;
    return dai_doc_sync_node_of_body(state().sync, hit.body);
}

namespace {

bool route_on_floor(dai_node floor, dai_vec3 from, dai_vec3 to, FigureRoute *out) {
    std::vector<dai_body> parts;
    bodies_under(floor, &parts);
    std::vector<dai_vec3> points(MAX_STEPS);
    uint32_t count = 0;
    out->result = dai_nav_floor_path(navigation(), parts.data(), (uint32_t)parts.size(), from, to,
                                     points.data(), (uint32_t)points.size(), &count);
    for (uint32_t i = 0; i < count && i < points.size(); ++i) out->steps.push_back({ points[i], 0 });
    out->moving = true;
    return out->result != DAI_NAV_NONE;
}

// Across the gap between a jetty and a boat, a platform and a lift: nothing is
// baked there, so the last step is taken straight.
void step_across(dai_vec3 from, dai_vec3 to, FigureRoute *route) {
    const float reach = 1.5f, step = dai_nav_settings_default().max_step;
    const dai_vec3 end = route->steps.empty() ? from : route->steps.back().point;
    if (std::hypot(to.x - end.x, to.z - end.z) > reach || std::fabs(to.y - end.y) > step) return;
    route->steps.push_back({ to, 0 });
    route->result = DAI_NAV_COMPLETE;
}

}  // namespace

FigureRoute find_figure_route(dai_vec3 from, dai_vec3 to, const dai_nav_agent &agent, dai_node walker) {
    FigureRoute route;
    const dai_node floor = floor_under(from, walker), goal_floor = floor_under(to, walker);
    if (floor && floor == goal_floor && route_on_floor(floor, from, to, &route)) return route;
    dai_nav *nav = navigation();
    update_way_links(nav);
    route.steps.resize(MAX_STEPS);
    uint32_t count = 0;
    route.result = dai_nav_route(nav, from, to, &agent, route.steps.data(), (uint32_t)route.steps.size(), &count);
    route.steps.resize(std::min<size_t>(count, MAX_STEPS));
    route.moving = floor || goal_floor;
    if (route.result != DAI_NAV_COMPLETE && route.moving) step_across(from, to, &route);
    return route;
}

}  // namespace daigame

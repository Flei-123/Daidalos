// Ways on floors that move: a grid per floor, baked in the floor's own frame.
#include "nav_links.hpp"

#include "dai_vecmath.hpp"

#include <algorithm>

namespace dainav {
namespace {

struct Frame3 {
    dai_vec3 origin;
    dai_quat turn;
    dai_vec3 local(dai_vec3 p) const {
        return daimath::rotate(daimath::conjugate(turn), { p.x - origin.x, p.y - origin.y, p.z - origin.z });
    }
    dai_vec3 world(dai_vec3 p) const {
        const dai_vec3 r = daimath::rotate(turn, p);
        return { r.x + origin.x, r.y + origin.y, r.z + origin.z };
    }
};

// Millimetres: a floor that only moved as a whole must give the same key.
void add_rounded(dai::Checksum *key, dai_vec3 v) {
    key->val(millimetres(v.x));
    key->val(millimetres(v.y));
    key->val(millimetres(v.z));
}

FloorGrid *floor_grid(dai_nav *nav, const dai_body *parts, uint32_t count, Frame3 *frame) {
    const dai::BodySlot *floor = count ? daiengine::resolve(nav->world, parts[0]) : nullptr;
    if (!floor) return nullptr;
    *frame = { shape_origin(*floor), floor->cur_rot };
    std::vector<Solid> solids;
    dai::Checksum key;
    key.val(nav->settings);
    for (uint32_t i = 0; i < count; ++i) {
        const dai::BodySlot *body = daiengine::resolve(nav->world, parts[i]);
        if (!body || body->desc.sensor) continue;
        const dai_vec3 at = frame->local(shape_origin(*body));
        const dai_quat turn = daimath::qmul(daimath::conjugate(frame->turn), body->cur_rot);
        add_rounded(&key, at);
        add_rounded(&key, { turn.x, turn.y, turn.z });
        add_rounded(&key, body->desc.half_extent);
        append_body(*body, at, turn, &solids);
    }
    FloorGrid &grid = nav->floors[parts[0]];
    if (grid.key == key.h) return &grid;
    dai_nav_settings settings = nav->settings;
    settings.bounds_min = settings.bounds_max = {};
    grid.grid = build_grid(settings, solids, Terrain());
    grid.key = key.h;
    return &grid;
}

}  // namespace
}  // namespace dainav

dai_nav_result dai_nav_floor_path(dai_nav *nav, const dai_body *parts, uint32_t part_count, dai_vec3 from,
                                  dai_vec3 to, dai_vec3 *points, uint32_t max, uint32_t *count) {
    using namespace dainav;
    if (count) *count = 0;
    if (!nav) return DAI_NAV_NONE;
    Frame3 frame{};
    FloorGrid *floor = floor_grid(nav, parts, part_count, &frame);
    if (!floor) return DAI_NAV_NONE;
    const std::vector<uint8_t> open(floor->grid.nodes.size(), 0);
    const float step = nav->settings.max_step;
    const dai_vec3 a = frame.local(from), b = frame.local(to);
    const int start = nearest_node(floor->grid, &open, a, step, 2.0f);
    const int goal = nearest_node(floor->grid, &open, b, step, 2.0f);
    if (start == NO_NODE) return DAI_NAV_NONE;
    const int towards = goal != NO_NODE ? goal : nearest_node(floor->grid, &open, b, 1e9f, 16.0f);
    const Route route = find_route(floor->grid, open, start, towards == NO_NODE ? start : towards, &floor->memory);
    const std::vector<int> corners = straighten(floor->grid, open, route.nodes);
    std::vector<dai_nav_step> way;
    for (size_t i = 1; i < corners.size(); ++i) way.push_back({ floor->grid.point(corners[i]), 0 });
    const bool complete = route.complete && goal != NO_NODE;
    if (complete) end_at(floor->grid, goal, b, &way);
    for (uint32_t i = 0; points && i < max && i < way.size(); ++i) points[i] = frame.world(way[i].point);
    if (count) *count = (uint32_t)way.size();
    return complete ? DAI_NAV_COMPLETE : DAI_NAV_PARTIAL;
}

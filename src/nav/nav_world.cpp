// The C API: which bodies of a world are ground, which are in the way, and when
// the bake is out of date.
#include "nav_grid.hpp"
#include "nav_search.hpp"

#include "dai_vecmath.hpp"
#include "dai_world.hpp"

#include <algorithm>
#include <chrono>
#include <map>

using dainav::NO_NODE;

struct dai_nav {
    dai_world *world = nullptr;
    dai_nav_settings settings{};
    std::map<dai_body, dai_nav_role> roles;
    dainav::Grid grid;
    std::vector<uint8_t> blocked;           // per node
    dainav::SearchMemory memory;
    std::vector<uint8_t> out_of_reach;      // of the last start dai_nav_reach was asked for
    uint64_t ground_key = 0, obstacle_key = 0;
    uint32_t builds = 0;
    float build_ms = 0;
};

namespace {

// Paths start and end on ground at most this far from the point asked about.
const float SNAP_REACH = 2.0f;

enum class Use { GROUND, OBSTACLE, UNSEEN };

Use use_of(const dai_nav &nav, dai_body id, const dai::BodySlot &body) {
    const auto role = nav.roles.find(id);
    const dai_nav_role chosen = role == nav.roles.end() ? DAI_NAV_AUTO : role->second;
    if (chosen == DAI_NAV_IGNORE || body.desc.sensor) return Use::UNSEEN;
    if (chosen == DAI_NAV_OBSTACLE || body.desc.motion == DAI_KINEMATIC) return Use::OBSTACLE;
    return body.desc.motion == DAI_STATIC ? Use::GROUND : Use::UNSEEN;
}

template <typename Fn>
void each_body(const dai_nav &nav, Use use, Fn fn) {
    const dai_world &w = *nav.world;
    for (uint32_t i = 0; i < w.slot_end; ++i) {
        const dai::BodySlot &body = w.slots[i];
        if (body.alive && use_of(nav, daiengine::pack(i, body.generation), body) == use) fn(body);
    }
}

uint64_t pose_key(const dai_nav &nav, Use use) {
    dai::Checksum key;
    each_body(nav, use, [&](const dai::BodySlot &b) {
        key.val(b.desc.shape);
        key.val(b.desc.half_extent);
        key.val(b.cur_pos);
        key.val(b.cur_rot);
        for (const dai_compound_part &p : b.parts) { key.val(p.half_extent); key.val(p.offset); key.val(p.rotation); }
    });
    return key.h;
}

std::vector<dainav::Solid> solids_of(const dai_nav &nav, Use use) {
    std::vector<dainav::Solid> solids;
    each_body(nav, use, [&](const dai::BodySlot &b) {
        dai_vec3 origin = b.cur_pos;
        if (b.desc.shape == DAI_SHAPE_COMPOUND) {
            // The backend reports a compound's centre of mass; its parts are
            // placed relative to the origin it was described with.
            const dai_vec3 to_centre = daimath::rotate(
                daimath::conjugate(b.desc.rotation), { b.spawn_pos.x - b.desc.position.x,
                b.spawn_pos.y - b.desc.position.y, b.spawn_pos.z - b.desc.position.z });
            const dai_vec3 now = daimath::rotate(b.cur_rot, to_centre);
            origin = { origin.x - now.x, origin.y - now.y, origin.z - now.z };
        }
        dainav::append_solids(b.desc, b.parts.data(), (uint32_t)b.parts.size(), origin, b.cur_rot, &solids);
    });
    return solids;
}

void bake(dai_nav *nav) {
    const auto start = std::chrono::steady_clock::now();
    const dai_world &w = *nav->world;
    dainav::Terrain terrain;
    if (!w.terrain_heights.empty()) {
        terrain.heights = w.terrain_heights.data();
        terrain.samples = (int)w.terrain.samples;
        terrain.spacing = w.terrain.spacing;
        terrain.origin = w.terrain.origin;
    }
    nav->grid = dainav::build_grid(nav->settings, solids_of(*nav, Use::GROUND), terrain);
    nav->build_ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    ++nav->builds;
}

// Marks every node the agent cannot stand on because of where obstacles are now.
void block(dai_nav *nav) {
    const dainav::Grid &g = nav->grid;
    nav->blocked.assign(g.nodes.size(), 0);
    const float radius = nav->settings.agent_radius / g.frame.cell;     // in cells
    const int reach = (int)radius + 1;
    const int32_t step = dainav::millimetres(nav->settings.max_step);
    const int32_t height = dainav::millimetres(nav->settings.agent_height);
    for (const dainav::Solid &solid : solids_of(*nav, Use::OBSTACLE))
        dainav::rasterize(solid, g.frame, [&](int column, float low, float high, float) {
            const int32_t bottom = dainav::millimetres(low), top = dainav::millimetres(high);
            for (int dz = -reach; dz <= reach; ++dz)
                for (int dx = -reach; dx <= reach; ++dx) {
                    const float gap_x = std::max(0.0f, std::abs(dx) - 0.5f), gap_z = std::max(0.0f, std::abs(dz) - 0.5f);
                    const int x = column % g.frame.nx + dx, z = column / g.frame.nx + dz;
                    if (gap_x * gap_x + gap_z * gap_z >= radius * radius || !g.frame.inside(x, z)) continue;
                    const int near = g.frame.column(x, z);
                    for (uint32_t i = g.first[near]; i < g.first[near + 1]; ++i) {
                        const int32_t floor = g.nodes[i].height;
                        if (top > floor + step && bottom < floor + height) nav->blocked[i] = 1;
                    }
                }
        });
}

void refresh(dai_nav *nav) {
    dai::Checksum ground;
    ground.val(nav->settings);
    ground.val(nav->world->terrain_revision);
    ground.val(pose_key(*nav, Use::GROUND));
    const bool rebake = !nav->builds || ground.h != nav->ground_key;
    if (rebake) { bake(nav); nav->ground_key = ground.h; }
    const uint64_t obstacles = pose_key(*nav, Use::OBSTACLE);
    if (!rebake && obstacles == nav->obstacle_key) return;
    block(nav);
    nav->obstacle_key = obstacles;
    nav->out_of_reach.clear();
}

int snap(const dai_nav &nav, dai_vec3 p) {
    return dainav::nearest_node(nav.grid, &nav.blocked, p, nav.settings.max_step, SNAP_REACH);
}

// An agent may stand where an obstacle has just closed in; it must get out.
int start_node(const dai_nav &nav, dai_vec3 from) {
    return dainav::nearest_node(nav.grid, nullptr, from, nav.settings.max_step, SNAP_REACH);
}

}  // namespace

dai_nav_settings dai_nav_settings_default(void) {
    dai_nav_settings s{};
    s.cell_size = 0.25f;
    s.agent_radius = 0.35f;
    s.agent_height = 1.8f;
    s.max_step = 0.4f;
    s.max_slope_deg = 45.0f;
    return s;
}

dai_nav *dai_nav_create(dai_world *world) {
    if (!world) return nullptr;
    dai_nav *nav = new dai_nav();
    nav->world = world;
    nav->settings = dai_nav_settings_default();
    return nav;
}

void dai_nav_destroy(dai_nav *nav) { delete nav; }

void dai_nav_configure(dai_nav *nav, const dai_nav_settings *s) {
    if (!nav || !s) return;
    const dai_nav_settings defaults = dai_nav_settings_default();
    nav->settings = *s;
    if (!(s->cell_size > 0)) nav->settings.cell_size = defaults.cell_size;
    if (!(s->agent_radius >= 0)) nav->settings.agent_radius = defaults.agent_radius;
    if (!(s->agent_height > 0)) nav->settings.agent_height = defaults.agent_height;
    if (!(s->max_step >= 0)) nav->settings.max_step = defaults.max_step;
    if (!(s->max_slope_deg > 0 && s->max_slope_deg < 90)) nav->settings.max_slope_deg = defaults.max_slope_deg;
}

void dai_nav_set_role(dai_nav *nav, dai_body body, dai_nav_role role) {
    if (!nav || !body) return;
    if (role == DAI_NAV_AUTO) nav->roles.erase(body);
    else nav->roles[body] = role;
}

dai_nav_result dai_nav_path(dai_nav *nav, dai_vec3 from, dai_vec3 to, dai_vec3 *points, uint32_t max,
                            uint32_t *count) {
    if (count) *count = 0;
    if (!nav) return DAI_NAV_NONE;
    refresh(nav);
    const int start = start_node(*nav, from);
    if (start == NO_NODE) return DAI_NAV_NONE;
    const int goal = snap(*nav, to);
    // A goal off the mesh is still walked towards, from the node nearest to it.
    int towards = goal;
    if (towards == NO_NODE) {
        towards = dainav::nearest_node(nav->grid, nullptr, to, 1e9f, 16.0f);
        if (towards == NO_NODE) towards = start;
    }
    const dainav::Route route = dainav::find_route(nav->grid, nav->blocked, start, towards, &nav->memory);
    const std::vector<int> corners = dainav::straighten(nav->grid, nav->blocked, route.nodes);
    const bool complete = route.complete && goal != NO_NODE;
    std::vector<dai_vec3> way;
    for (size_t i = 1; i < corners.size(); ++i) way.push_back(nav->grid.point(corners[i]));
    if (complete) {
        const dai_vec3 end = nav->grid.point(goal);
        const float cell = nav->grid.frame.cell;
        // The goal itself where its own cell was reached, not the cell's centre.
        if (std::abs(to.x - end.x) <= cell && std::abs(to.z - end.z) <= cell) {
            if (!way.empty()) way.pop_back();
            way.push_back({ to.x, end.y, to.z });
        } else if (way.empty()) {
            way.push_back(end);
        }
    }
    for (uint32_t i = 0; points && i < max && i < way.size(); ++i) points[i] = way[i];
    if (count) *count = (uint32_t)way.size();
    return complete ? DAI_NAV_COMPLETE : DAI_NAV_PARTIAL;
}

int dai_nav_nearest(dai_nav *nav, dai_vec3 p, dai_vec3 *out) {
    if (!nav) return 0;
    refresh(nav);
    const int node = snap(*nav, p);
    if (node == NO_NODE) return 0;
    if (out) *out = nav->grid.point(node);
    return 1;
}

int dai_nav_reach(dai_nav *nav, dai_vec3 from, dai_vec3 to, float distance, dai_vec3 *out) {
    if (!nav) return 0;
    refresh(nav);
    const int start = start_node(*nav, from);
    if (start == NO_NODE) return 0;
    // Links go both ways, so whoever stands in the marked part can use the same marks.
    if (nav->out_of_reach.empty() || nav->out_of_reach[start])
        dainav::mark_out_of_reach(nav->grid, nav->blocked, start, &nav->out_of_reach);
    const int node = dainav::nearest_node(nav->grid, &nav->out_of_reach, to, nav->settings.max_step, distance);
    if (node == NO_NODE) return 0;
    if (out) *out = nav->grid.point(node);
    return 1;
}

void dai_nav_info(dai_nav *nav, dai_nav_stats *out) {
    if (!nav || !out) return;
    refresh(nav);
    const dainav::Frame &f = nav->grid.frame;
    *out = dai_nav_stats{};
    out->columns_x = (uint32_t)f.nx;
    out->columns_z = (uint32_t)f.nz;
    out->nodes = (uint32_t)nav->grid.nodes.size();
    out->blocked = (uint32_t)std::count(nav->blocked.begin(), nav->blocked.end(), 1);
    out->builds = nav->builds;
    out->cell_size = f.cell;
    out->build_ms = nav->build_ms;
    out->bounds_min = { f.x0, 0, f.z0 };
    out->bounds_max = { f.x0 + f.nx * f.cell, 0, f.z0 + f.nz * f.cell };
}

uint64_t dai_nav_checksum(dai_nav *nav) {
    if (!nav) return 0;
    refresh(nav);
    dai::Checksum sum;
    for (size_t i = 0; i < nav->grid.nodes.size(); ++i) {
        sum.val(nav->grid.nodes[i].column);
        sum.val(nav->grid.nodes[i].height);
        sum.val(nav->blocked[i]);
    }
    return sum.h;
}

uint32_t dai_nav_points(dai_nav *nav, dai_vec3 *out, uint8_t *blocked, uint32_t max) {
    if (!nav) return 0;
    refresh(nav);
    const uint32_t total = (uint32_t)nav->grid.nodes.size();
    for (uint32_t i = 0; i < total && i < max; ++i) {
        if (out) out[i] = nav->grid.point((int)i);
        if (blocked) blocked[i] = nav->blocked[i];
    }
    return total;
}

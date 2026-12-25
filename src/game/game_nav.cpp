// The running game's walkable ground (src/nav/) and nav.* in behaviours.
#include "game_state.hpp"
#include "script_calls.hpp"

namespace daigame {
namespace {

void apply_roles(State &g) {
    std::vector<dai_body> bodies;
    for (const auto &[node, role] : g.run.nav_roles) {
        bodies.clear();
        bodies_under(node, &bodies);
        for (dai_body body : bodies) dai_nav_set_role(g.nav, body, role);
    }
}

dai_vec3 vec3_at(const CallArgs &a, int first) {
    return dai_vec3{ (float)a.at(first), (float)a.at(first + 1), (float)a.at(first + 2) };
}

void push(std::vector<double> *out, dai_vec3 p) { out->insert(out->end(), { p.x, p.y, p.z }); }

// Answers status (1 complete, 2 partial) and the waypoints.
void path(const CallArgs &a, std::vector<double> *out) {
    std::vector<dai_vec3> points;
    const dai_nav_result result = find_path(vec3_at(a, 0), vec3_at(a, 3), &points);
    if (result == DAI_NAV_NONE) return;
    out->push_back(result);
    for (const dai_vec3 &p : points) push(out, p);
}

void nearest(const CallArgs &a, std::vector<double> *out) {
    dai_vec3 found{};
    if (dai_nav_nearest(navigation(), vec3_at(a, 0), &found)) push(out, found);
}

// values: cell, radius, height, step, slope, bounds min, bounds max; 0 = default.
double setup(const CallArgs &a) {
    dai_nav_settings s = dai_nav_settings_default();
    float *fields[] = { &s.cell_size, &s.agent_radius, &s.agent_height, &s.max_step, &s.max_slope_deg };
    for (int i = 0; i < 5; ++i)
        if (a.at(i) > 0) *fields[i] = (float)a.at(i);
    s.bounds_min = vec3_at(a, 5);
    s.bounds_max = vec3_at(a, 8);
    state().run.nav_settings = s;
    return 0;
}

// values: node, dai_nav_role.
double set_role(const CallArgs &a) {
    const dai_node node = (dai_node)(uint32_t)a.at(0);
    const dai_nav_role role = (dai_nav_role)(int)a.at(1);
    std::vector<dai_body> bodies;
    bodies_under(node, &bodies);
    if (role == DAI_NAV_AUTO) {
        state().run.nav_roles.erase(node);
        for (dai_body body : bodies) dai_nav_set_role(navigation(), body, role);
    } else {
        state().run.nav_roles[node] = role;
    }
    return 0;
}

const NumberCall NUMBERS[] = { { "nav.setup", setup }, { "nav.role", set_role } };
const ListCall LISTS[] = { { "nav.path", path }, { "nav.nearest", nearest } };

}  // namespace

dai_nav *navigation() {
    State &g = state();
    if (!g.world) return nullptr;
    if (!g.nav) g.nav = dai_nav_create(g.world);
    dai_nav_settings settings = g.run.nav_settings;
    // Unless the game set a floor itself: nobody walks on the bed of a lake.
    if (g.run.land.has_shore && settings.bounds_min.y >= settings.bounds_max.y) {
        settings.bounds_min.y = g.run.land.shore - settings.max_step;
        settings.bounds_max.y = 1e6f;
    }
    dai_nav_configure(g.nav, &settings);
    apply_roles(g);
    return g.nav;
}

dai_nav_result find_path(dai_vec3 from, dai_vec3 to, std::vector<dai_vec3> *points) {
    dai_nav *nav = navigation();
    uint32_t count = 0;
    points->resize(256);
    dai_nav_result result = dai_nav_path(nav, from, to, points->data(), (uint32_t)points->size(), &count);
    if (count > points->size()) {
        points->resize(count);
        result = dai_nav_path(nav, from, to, points->data(), count, &count);
    }
    points->resize(count);
    return result;
}

void release_navigation() {
    dai_nav_destroy(state().nav);
    state().nav = nullptr;
}

CallTable nav_calls() {
    CallTable table;
    table.numbers = NUMBERS;
    table.number_count = sizeof(NUMBERS) / sizeof(NUMBERS[0]);
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame

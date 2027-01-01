// The land of the scene (docs/LAND.md): which nodes are terrain, water, scatters,
// sky and air, and the ground everything stands on - for the physics here, for the
// eye in game_ground.cpp, game_water.cpp, game_scatter.cpp and game_air.cpp.
#include "game_state.hpp"
#include "land_edit.hpp"
#include "staging.hpp"
#include "sea/sea.hpp"

#include "dai_air.h"
#include "dai_ground.h"
#include "dai_sky.h"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const uint32_t SEARCH_TICKS = 30;

void take_first(dai_node *slot, dai_node node, const char *what) {
    if (*slot == DAI_INVALID_NODE) *slot = node;
    else log("land: more than one %s, only the first one counts", what);
}

// Finding them means reading every node, so it is done now and then only.
void search_nodes(LandRun *land) {
    const uint64_t revision = dai_doc_revision(state().doc);
    if (land->ticks_since_search++ % SEARCH_TICKS != 0 || land->revision == revision) return;
    land->revision = revision;
    land->terrain = land->water = land->sky = land->air = land->storm = DAI_INVALID_NODE;
    land->scatters.clear();
    for (dai_node n : all_nodes(state().doc)) {
        const dai_node_desc *record = dai_doc_peek(state().doc, n);
        if (!record || !dai_node_is_land(record)) continue;
        const dai_node_desc &r = *record;
        if (r.terrain) take_first(&land->terrain, n, "terrain");
        else if (r.water) take_first(&land->water, n, "water");
        else if (r.sky) take_first(&land->sky, n, "sky");
        else if (r.air) take_first(&land->air, n, "air");
        else if (r.storm) take_first(&land->storm, n, "storm");
        else land->scatters.push_back(n);
    }
}

void read_ground(const dai_node_desc &r, GroundCache *cache) {
    char key[256];
    std::snprintf(key, sizeof(key), "%s|%g|%g|%g", r.terrain_heights, r.terrain_size, r.terrain_low, r.terrain_high);
    if (cache->file == key) return;
    cache->file = key;
    std::string error;
    std::vector<uint8_t> bytes;
    cache->usable = read_land_file(r.terrain_heights, &bytes, &error) &&
                    dailand::read_heights(r.terrain_heights, bytes.data(), bytes.size(),
                                          { r.terrain_size, r.terrain_low, r.terrain_high }, &cache->heights, &error);
    if (cache->usable)
        log("terrain '%s': %u x %u samples, %g m apart, %g to %g m", r.terrain_heights, cache->heights.samples,
            cache->heights.samples, cache->heights.spacing, cache->heights.lowest, cache->heights.highest);
    else
        log("terrain '%s': %s", r.terrain_heights, error.c_str());
}

void make_solid(const dai_node_desc &r, LandRun *land) {
    const dai_surface surface = dai_node_surface(&r);
    const dai_vec3 at = land->ground.node;
    char key[512];
    std::snprintf(key, sizeof(key), "%s#%u|%g %g %g|%g %g %g %g|%g", state().ground.file.c_str(), state().ground.version, at.x, at.y, at.z,
                  surface.friction_static, surface.friction_kinetic, surface.friction_rolling, surface.tire_grip,
                  r.restitution);
    if (land->solid == key) return;
    land->solid = key;
    const dailand::Heights &map = *land->ground.map;
    const dai_terrain_shape shape{ map.values.data(), map.samples, map.spacing, land->ground.origin(),
                                   surface.friction_static, r.restitution, surface.friction_kinetic,
                                   surface.friction_rolling, surface.tire_grip };
    if (dai_world_set_terrain(state().world, &shape) != DAI_OK) log("terrain: the physics cannot collide with it");
}

void find_shore(LandRun *land) {
    dai_vec3 surface{};
    land->has_shore = land->water && live_transform(land->water, &surface, nullptr);
    land->shore = surface.y;
}

}  // namespace

bool land_record(dai_node node, dai_node_desc *out) {
    return node && dai_doc_get(state().doc, node, out) == DAI_OK && dai_node_is_land(out) && !out->hidden;
}

bool read_land_file(const char *name, std::vector<uint8_t> *out, std::string *error) {
    size_t size = 0;
    void *bytes = dai_vfs_read((std::string("assets/") + name).c_str(), &size);
    if (!bytes) {
        *error = dai_vfs_last_error();
        return false;
    }
    const uint8_t *first = static_cast<const uint8_t *>(bytes);
    out->assign(first, first + size);
    dai_vfs_free(bytes);
    return true;
}

void follow_ground() {
    State &g = state();
    LandRun &land = g.run.land;
    dai_node_desc r{};
    const bool wanted = land_record(land.terrain, &r) && r.terrain;
    if (wanted) read_ground(r, &g.ground);
    restore_dug_ground();
    if (!wanted || !g.ground.usable) {
        land.ground.map = nullptr;
        return;
    }
    land.ground.map = &g.ground.heights;
    live_transform(land.terrain, &land.ground.node, nullptr);
}

void update_land(double dt) {
    LandRun &land = state().run.land;
    const bool first = land.ticks_since_search == 0;
    search_nodes(&land);
    if (first) find_shore(&land);
    follow_ground();
    update_storm(dt);
    dai_node_desc r{};
    if (land.ground.map && land_record(land.terrain, &r)) {
        make_solid(r, &land);
    } else if (!land.solid.empty()) {
        land.solid.clear();
        dai_world_set_terrain(state().world, nullptr);
    }
    if (land_record(land.water, &r)) land.waves.go(r.water_flow, dt);
    if (land_record(land.air, &r)) land.mist.go(r.air_drift, dt);
    update_splashes(dt);
    if (!land_record(land.sky, &r)) return;
    land.clouds.go(cloud_speed(r), dt);
    land.cloud_shapes.go(dai_vec3{ cloud_change(r), 0, 0 }, dt);
}

double since_tick(float alpha) { return (alpha - 1.0) * tick_seconds(); }
double land_seconds(double late) { return (double)run_tick() * tick_seconds() + late; }

void release_land() {
    State &g = state();
    if (g.renderer) {
        dai_render_terrain(g.renderer, nullptr);
        dai_render_water(g.renderer, nullptr);
        dai_render_ground_look(g.renderer, nullptr);
        dai_render_painted_sky(g.renderer, nullptr);
        dai_render_air(g.renderer, nullptr);
        release_storm_look();
    }
    release_sea();
    if (g.renderer) release_scatters();
    g.ground = GroundCache();
}

bool ground_height(float x, float z, float *y) { return state().run.land.ground.height_at(x, z, y); }

bool water_height(float x, float z, float *y) {
    WaterPoint point;
    if (!water_at(x, z, &point)) return false;
    *y = point.y;
    return true;
}

bool land_box(dai_node node, dai_vec3 *middle, dai_vec3 *half) {
    const LandRun &land = state().run.land;
    dai_vec3 lo{}, hi{};
    dai_water_desc water{};
    if (node == land.terrain && land.ground.map) {
        const float side = land.ground.map->size() * 0.5f;
        const dai_vec3 at = land.ground.node;
        lo = dai_vec3{ at.x - side, at.y + land.ground.map->lowest, at.z - side };
        hi = dai_vec3{ at.x + side, at.y + land.ground.map->highest, at.z + side };
    } else if (node == land.water && water_now(&water)) {
        lo = dai_vec3{ water.min_x, water.level, water.min_z };
        hi = dai_vec3{ water.max_x, water.level, water.max_z };
    } else {
        const auto worn = std::find_if(state().scatters.begin(), state().scatters.end(),
                                       [&](const WornScatter &w) { return w.node == node && w.handle; });
        if (worn == state().scatters.end()) return false;
        lo = worn->lowest;
        hi = worn->highest;
    }
    *middle = dai_vec3{ (lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f };
    *half = dai_vec3{ (hi.x - lo.x) * 0.5f, (hi.y - lo.y) * 0.5f, (hi.z - lo.z) * 0.5f };
    return true;
}

float land_reach(dai_vec3 from) {
    const dailand::Ground &ground = state().run.land.ground;
    if (!ground.map) return 0;
    const float half = ground.map->size() * 0.5f;
    return std::hypot(std::fabs(from.x - ground.node.x) + half, std::fabs(from.z - ground.node.z) + half);
}

}  // namespace daigame

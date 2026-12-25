// The scatters of the scene as the renderer wants them: places, model, far card.
#include "game_state.hpp"

#include "dai_scatter.h"
#include "land/scatter_rules.hpp"

#include <algorithm>
#include <cstring>

namespace daigame {
namespace {

// Everything the places and the look depend on.
std::string key_of(const dai_node_desc &r, const dai_vec3 &at) {
    const LandRun &land = state().run.land;
    const dai_vec3 ground = land.ground.node;
    char key[1024];
    std::snprintf(key, sizeof(key), "%s|%s|%g %g %g|%g|%g %g|%g|%g %g|%g %g|%g|%d|%g|%s|%g %g %g", r.asset,
                  r.scatter_places, at.x, at.y, at.z, r.scatter_density, r.scatter_size.x, r.scatter_size.z,
                  r.scatter_slope, r.scatter_low, r.scatter_high, r.scatter_smallest, r.scatter_largest, r.scatter_tint,
                  r.scatter_seed, r.scatter_far, land.ground.map ? state().ground.file.c_str() : "", ground.x, ground.y,
                  ground.z);
    return key;
}

dailand::ScatterRules rules_of(const dai_node_desc &r) {
    dailand::ScatterRules rules;
    rules.density = r.scatter_density;
    rules.size_x = r.scatter_size.x;
    rules.size_z = r.scatter_size.z;
    rules.slope = r.scatter_slope;
    rules.low = r.scatter_low;
    rules.high = r.scatter_high;
    rules.smallest = r.scatter_smallest;
    rules.largest = r.scatter_largest;
    rules.tint = r.scatter_tint;
    rules.seed = (uint32_t)r.scatter_seed;
    return rules;
}

std::vector<dai_scatter_place> places_by_rule(const dai_node_desc &r, dai_vec3 at) {
    const dailand::Ground &ground = state().run.land.ground;
    dailand::ScatterRules rules = rules_of(r);
    if ((rules.size_x <= 0 || rules.size_z <= 0) && ground.map) {
        rules.size_x = rules.size_z = ground.map->size();
        at = ground.node;
    }
    dai_water_desc water{};
    if (water_now(&water)) rules.water = &water;
    float density = 0;
    std::vector<dai_scatter_place> places = dailand::scatter_by_rule(rules, ground, at, &density);
    if (density < rules.density && !places.empty())
        log("scatter '%s': thinned out to %g per hectare, the area is too large for %g", r.name, density, rules.density);
    return places;
}

std::vector<dai_scatter_place> places_from_file(const dai_node_desc &r, dai_vec3 at) {
    std::vector<uint8_t> file;
    std::vector<dai_scatter_place> places;
    std::string error;
    if (read_land_file(r.scatter_places, &file, &error) &&
        dailand::read_places((const char *)file.data(), file.size(), at, r.scatter_tint, &places, &error))
        return places;
    log("scatter '%s': %s: %s", r.name, r.scatter_places, error.c_str());
    return {};
}

std::vector<dai_render_part> parts_of(const char *asset) {
    std::vector<dai_render_part> parts(resolve_asset(asset, nullptr, 0, nullptr));
    if (!parts.empty()) resolve_asset(asset, parts.data(), (uint32_t)parts.size(), nullptr);
    return parts;
}

void measure(const std::vector<dai_scatter_place> &places, WornScatter *worn) {
    if (places.empty()) return;
    worn->lowest = worn->highest = places[0].position;
    for (const dai_scatter_place &p : places) {
        worn->lowest = dai_vec3{ std::min(worn->lowest.x, p.position.x), std::min(worn->lowest.y, p.position.y),
                                 std::min(worn->lowest.z, p.position.z) };
        worn->highest = dai_vec3{ std::max(worn->highest.x, p.position.x), std::max(worn->highest.y, p.position.y),
                                  std::max(worn->highest.z, p.position.z) };
    }
}

void release(WornScatter *worn) {
    if (worn->handle) dai_render_scatter_destroy(state().renderer, worn->handle);
    dailand::release_far_card(state().renderer, &worn->card);
}

void dress(const dai_node_desc &r, dai_vec3 at, WornScatter *worn) {
    const std::vector<dai_render_part> parts = parts_of(r.asset);
    if (parts.empty()) {
        log("scatter '%s': no model '%s'", r.name, r.asset);
        return;
    }
    const std::vector<dai_scatter_place> places = r.scatter_places[0] ? places_from_file(r, at) : places_by_rule(r, at);
    log("scatter '%s': %zu copies of %s", r.name, places.size(), r.asset);
    if (places.empty()) return;
    measure(places, worn);
    const bool has_card = dailand::make_far_card(state().renderer, parts.data(), (uint32_t)parts.size(), &worn->card);
    const dai_render_part far_part = worn->card.part(), shadow = worn->card.shadow();
    const dai_scatter_desc d{ places.data(), (uint32_t)places.size(), parts.data(), (uint32_t)parts.size(),
                              has_card ? &far_part : nullptr, has_card ? &shadow : nullptr, r.scatter_far };
    worn->handle = dai_render_scatter_create(state().renderer, &d);
    if (!worn->handle) log("scatter '%s': %s", r.name, dai_render_last_error(state().renderer));
}

}  // namespace

// Kept by their key over takes and restarts, so the forest of a film is planted
// once and not with every shot.
void apply_scatters() {
    State &g = state();
    if (g.scatters.empty() && g.run.land.scatters.empty()) return;
    std::vector<WornScatter> kept;
    for (dai_node node : g.run.land.scatters) {
        dai_node_desc r{};
        dai_vec3 at{};
        if (!land_record(node, &r) || !r.scatter || !live_transform(node, &at, nullptr)) continue;
        const std::string key = key_of(r, at);
        const auto known = std::find_if(g.scatters.begin(), g.scatters.end(),
                                        [&](const WornScatter &worn) { return worn.key == key; });
        if (known != g.scatters.end()) {
            kept.push_back(*known);
            g.scatters.erase(known);
        } else {
            kept.emplace_back();
            kept.back().key = key;
            dress(r, at, &kept.back());
        }
        kept.back().node = node;
    }
    for (WornScatter &worn : g.scatters) release(&worn);
    g.scatters.swap(kept);
}

void release_scatters() {
    for (WornScatter &worn : state().scatters) release(&worn);
    state().scatters.clear();
}

}  // namespace daigame

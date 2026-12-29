#include "game_state.hpp"
#include "staging.hpp"

#include <algorithm>

namespace daigame {
namespace {

const uint32_t ADDED = 0x80000000u;     // owners of what is drawn beside the scene's entities, by its place there
const uint32_t FRESH = 0xC0000000u;     // likewise of what is made anew for each picture

// The scene as it stands now, into State::instances, owners and joints.
uint32_t list_things(float alpha) {
    State &g = state();
    // A model asset draws several parts per entity.
    g.instances.resize(std::max<size_t>(8192, dai_scene_count(g.scene) * 4));
    hide_posed_nodes();
    power_surfaces();       // the things carry it, so it has to be in what a tick keeps
    const uint32_t own = dai_scene_instances(g.scene, g.instances.data(), (uint32_t)g.instances.size(), alpha);
    g.owners.assign(dai_scene_drawn_entities(g.scene), dai_scene_drawn_entities(g.scene) + own);
    const uint32_t all = add_made_shapes(add_posed_models(own, alpha));
    for (uint32_t i = own; i < all; ++i) g.owners.push_back(ADDED + i - own);
    return all;
}

uint32_t with_fresh_shapes(uint32_t count) {
    State &g = state();
    const uint32_t all = add_fresh_shapes(count);
    for (uint32_t i = count; i < all; ++i) g.owners.push_back(FRESH + i - count);
    return all;
}

}  // namespace

void watch(const std::vector<dai_node> &nodes) { state().ticks.watched = nodes; }

void forget_ticks() { state().ticks = KeptTicks(); }

void keep_tick() {
    State &g = state();
    KeptTicks &ticks = g.ticks;
    paint_materials();      // the things name them
    std::swap(ticks.before, ticks.after);
    std::swap(ticks.places_before, ticks.places_after);
    const uint32_t count = list_things(1);
    ticks.after.things.assign(g.instances.begin(), g.instances.begin() + count);
    ticks.after.owners = g.owners;
    ticks.after.joints = g.joints;
    ticks.after.faces = g.face_weights;
    for (dai_node node : ticks.watched) {
        daibetween::Pose &place = ticks.places_after[node];
        live_transform(node, &place.position, &place.rotation);
    }
    ticks.kept = std::min(ticks.kept + 1, 2);
    ticks.alpha = 1;
}

void show_between(float alpha) { state().ticks.alpha = alpha; }

bool shown_transform(dai_node node, dai_vec3 *position, dai_quat *rotation) {
    const KeptTicks &ticks = state().ticks;
    const auto before = ticks.places_before.find(node), after = ticks.places_after.find(node);
    if (ticks.alpha >= 1 || before == ticks.places_before.end() || after == ticks.places_after.end())
        return live_transform(node, position, rotation) != 0;
    const daibetween::Pose pose = daibetween::blend(before->second, after->second, ticks.alpha);
    if (position) *position = pose.position;
    if (rotation) *rotation = pose.rotation;
    return true;
}

uint32_t things_to_draw(float alpha) {
    State &g = state();
    KeptTicks &ticks = g.ticks;
    if (ticks.kept < 2) return with_fresh_shapes(list_things(alpha));
    daibetween::blend(ticks.before, ticks.after, alpha, &ticks.shown);
    const uint32_t count = (uint32_t)ticks.shown.things.size();
    if (g.instances.size() < count) g.instances.resize(count);
    std::copy(ticks.shown.things.begin(), ticks.shown.things.end(), g.instances.begin());
    g.owners = ticks.shown.owners;
    g.joints = ticks.shown.joints;
    g.face_weights = ticks.shown.faces;
    return with_fresh_shapes(count);
}

}  // namespace daigame

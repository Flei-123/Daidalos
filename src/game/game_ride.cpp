// Connects the riding code (ride/) to the running scene and the script hosts.
#include "game_state.hpp"

namespace daigame {
namespace {

std::vector<dairide::Body> solid_bodies() {
    const State &g = state();
    std::vector<dairide::Body> out;
    if (!g.sync || !g.scene) return out;
    for (dai_node n : all_nodes(g.doc)) {
        const dai_entity entity = dai_doc_sync_entity(g.sync, n);
        const dai_body body = entity ? dai_scene_body(g.scene, entity) : 0;
        if (body) out.push_back({ n, body });
    }
    return out;
}

}  // namespace

void ride_step() {
    State &g = state();
    dairide::begin_tick(g.run.ride);
    const std::vector<dairide::Body> bodies = solid_bodies();
    dairide::hold_floors(g.run.ride, g.world, bodies);
    dairide::before_step(g.run.ride, g.world, bodies);
    dai_step(g.world);
    dairide::after_step(g.run.ride, g.world, bodies);
    dairide::release_floors(g.run.ride, g.world, (float)tick_seconds());
    dai_doc_sync_move_parts(g.sync);
}

void ride_carry() {
    dai_doc_sync_move_parts(state().sync);
    dairide::carry(state().run.ride, state().world, solid_bodies());
}

void ride_settle() {
    dairide::settle(state().run.ride, state().world, solid_bodies(), (float)tick_seconds());
}

dai_vec3 ride_momentum(dai_node n) {
    const auto it = state().run.ride.riders.find(n);
    return it == state().run.ride.riders.end() ? dai_vec3{} : it->second.momentum;
}

bool ride_standing(dai_node n) {
    const auto it = state().run.ride.riders.find(n);
    return it != state().run.ride.riders.end() && it->second.standing;
}

bool ride_moved(dai_node n, dai_vec3 *out) {
    const auto it = state().run.ride.riders.find(n);
    if (it == state().run.ride.riders.end() || !it->second.figure) return false;
    *out = it->second.moved;
    return true;
}

float ride_take_turn(dai_node n) {
    const auto it = state().run.ride.riders.find(n);
    if (it == state().run.ride.riders.end()) return 0;
    const float turn = it->second.turn;
    it->second.turn = 0;
    return turn;
}

}  // namespace daigame

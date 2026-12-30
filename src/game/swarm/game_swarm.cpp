// Swarm nodes (docs/SWARM.md): copies of the node's model that walk to a node or
// to the viewer, on the walkable ground of the navigation.
#include "../game_state.hpp"

#include <algorithm>
#include <cstring>

namespace daigame {
namespace {

const uint64_t REPATH_TICKS = 30;       // each walker asks for its way this often, not all in one tick
const float WAYPOINT_REACHED = 0.5f;
const uint32_t MOST_WALKERS = 300;

bool wanted(const dai_node_desc &r) { return r.swarm && !r.disabled && !r.hidden; }

dai_vec3 goal_of(const dai_node_desc &r) {
    State &g = state();
    if (std::strcmp(r.swarm_target, "camera")) {
        const dai_node target = dai_doc_find(g.doc, r.swarm_target);
        dai_vec3 at{};
        if (target && live_transform(target, &at, nullptr)) return at;
    }
    return viewer_eye();
}

void set_out(dai_node node, const dai_node_desc &r, WornSwarm *swarm) {
    dai_vec3 at{}, scale{ 1, 1, 1 };
    dai_quat turn{ 0, 0, 0, 1 };
    dai_doc_world_transform(state().doc, node, &at, &turn, &scale);
    swarm->walkers = swarm_start(std::min<uint32_t>(std::max(0, r.swarm_count), MOST_WALKERS), at, r.swarm_area,
                                 r.swarm_spacing, (uint32_t)r.swarm_seed);
}

// The next corner of the way on foot; straight at the goal where there is none.
void find_waypoint(Walker *w, dai_vec3 goal) {
    std::vector<dai_vec3> way;
    w->waypoint = goal;
    if (find_path(w->position, goal, &way) == DAI_NAV_NONE) return;
    for (const dai_vec3 &corner : way)
        if (std::hypot(corner.x - w->position.x, corner.z - w->position.z) > WAYPOINT_REACHED) {
            w->waypoint = corner;
            return;
        }
}

void advance(WornSwarm *swarm, const dai_node_desc &r, float dt) {
    const dai_vec3 goal = goal_of(r);
    for (size_t i = 0; i < swarm->walkers.size(); ++i)
        if (!swarm->started || (run_tick() + i) % REPATH_TICKS == 0) find_waypoint(&swarm->walkers[i], goal);
    swarm->started = true;
    swarm_step(swarm->walkers, goal, { r.swarm_speed, r.swarm_spacing, r.swarm_stop }, dt);
}

}  // namespace

void update_swarms(double dt) {
    State &g = state();
    for (dai_node node : all_nodes(g.doc)) {
        const dai_node_desc *record = dai_doc_peek(g.doc, node);
        if (!record || !wanted(*record)) {
            g.run.swarms.erase(node);
            continue;
        }
        const dai_node_desc &r = *record;
        WornSwarm &swarm = g.run.swarms[node];
        if (swarm.walkers.empty()) set_out(node, r, &swarm);
        advance(&swarm, r, (float)dt);
        // the node's own copy of the model is only what the walkers are made from
        if (const dai_entity e = dai_doc_sync_entity(g.sync, node)) dai_scene_set_visible(g.scene, e, 0);
    }
}

std::vector<dai_vec3> swarm_walkers(dai_node node) {
    std::vector<dai_vec3> out;
    const auto found = state().run.swarms.find(node);
    if (found != state().run.swarms.end())
        for (const Walker &w : found->second.walkers) out.push_back(w.position);
    return out;
}

dai_vec3 viewer_eye() { return state().has_viewer ? state().viewer : game_camera().eye; }

void set_viewer(dai_vec3 eye) {
    state().viewer = eye;
    state().has_viewer = true;
}

}  // namespace daigame

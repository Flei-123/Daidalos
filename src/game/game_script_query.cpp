// physics.* in behaviours: questions about the world that change nothing.
#include "game_state.hpp"
#include "script_calls.hpp"
#include "touch/touch.hpp"

#include "dai_query.h"

namespace daigame {
namespace {

// values: from xyz, direction xyz, max distance, skip sensors, then ignored nodes.
const int FIRST_IGNORED = 8;

dai_vec3 vec3_at(const CallArgs &a, int first) {
    return dai_vec3{ (float)a.at(first), (float)a.at(first + 1), (float)a.at(first + 2) };
}

// Answers node, distance, point xyz, normal xyz. Node 0: something without one.
void raycast(const CallArgs &a, std::vector<double> *out) {
    const State &g = state();
    std::vector<dai_body> ignored;
    for (int i = FIRST_IGNORED; i < a.count; ++i) bodies_under((dai_node)(uint32_t)a.at(i), &ignored);
    const dai_ray_filter filter{ ignored.data(), (uint32_t)ignored.size(), a.at(7) != 0 };
    dai_ray_hit hit{};
    if (!dai_raycast_filtered(g.world, vec3_at(a, 0), vec3_at(a, 3), (float)a.at(6), &filter, &hit)) return;
    // The terrain's collision body belongs to no entity; its node is the land's.
    const dai_node node = hit.body ? dai_doc_sync_node_of_body(g.sync, hit.body) : g.run.land.terrain;
    out->assign({ (double)node, hit.distance, hit.point.x, hit.point.y, hit.point.z,
                  hit.normal.x, hit.normal.y, hit.normal.z });
}

// values: a node, 0 for the bare world. Answers the index of its touch material.
void matter(const CallArgs &a, std::vector<double> *out) {
    out->assign({ (double)matter_of_node((dai_node)(uint32_t)a.at(0)) });
}

const ListCall LISTS[] = { { "raycast", raycast }, { "matter", matter } };

}  // namespace

CallTable query_calls() {
    CallTable table;
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame

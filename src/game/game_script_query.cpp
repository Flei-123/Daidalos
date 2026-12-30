// physics.* in behaviours: questions about the world that change nothing.
#include "game_state.hpp"
#include "script_calls.hpp"
#include "touch/touch.hpp"

#include "dai_query.h"

#include <cmath>

namespace daigame {
namespace {

// values: from xyz, direction xyz, max distance, what to skip, then ignored nodes.
const int FIRST_IGNORED = 8;
enum { SKIP_SENSORS = 1, SKIP_DYNAMIC = 2 };

dai_vec3 vec3_at(const CallArgs &a, int first) {
    return dai_vec3{ (float)a.at(first), (float)a.at(first + 1), (float)a.at(first + 2) };
}

// Answers node, distance, point xyz, normal xyz. Node 0: something without one.
void raycast(const CallArgs &a, std::vector<double> *out) {
    const State &g = state();
    std::vector<dai_body> ignored;
    for (int i = FIRST_IGNORED; i < a.count; ++i) bodies_under((dai_node)(uint32_t)a.at(i), &ignored);
    const int skip = (int)a.at(7);
    const dai_ray_filter filter{ ignored.data(), (uint32_t)ignored.size(), skip & SKIP_SENSORS, skip & SKIP_DYNAMIC };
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

// values: a node. Answers how far its floor has turned it since last asked.
void ground_turn(const CallArgs &a, std::vector<double> *out) {
    out->assign({ (double)ride_take_turn((dai_node)(uint32_t)a.at(0)) });
}

// values: a node. Answers the metres it walked in the last tick, nothing for what no script steers.
void moved(const CallArgs &a, std::vector<double> *out) {
    dai_vec3 way{};
    if (ride_moved((dai_node)(uint32_t)a.at(0), &way)) out->assign({ way.x, way.y, way.z });
}

// values: a node. Answers how many stand on it and how fast they walk on it, summed.
void load(const CallArgs &a, std::vector<double> *out) {
    const State &g = state();
    const uint32_t floor = (uint32_t)a.at(0);
    double count = 0, speed = 0;
    for (const auto &entry : g.run.ride.riders) {
        if (entry.second.floor != floor || !floor) continue;
        std::vector<dai_body> body;
        bodies_under(entry.first, &body);
        dai_vec3 linear{}, angular{};
        if (!body.empty()) dai_body_get_velocity(g.world, body.front(), &linear, &angular);
        count += 1;
        speed += std::sqrt(linear.x * linear.x + linear.z * linear.z);
    }
    out->assign({ count, speed });
}

const ListCall LISTS[] = { { "raycast", raycast }, { "matter", matter }, { "groundTurn", ground_turn },
                           { "moved", moved },
                           { "load", load } };

}  // namespace

CallTable query_calls() {
    CallTable table;
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame

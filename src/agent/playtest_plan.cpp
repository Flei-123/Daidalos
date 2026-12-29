#include "playtest_plan.hpp"

#include "playtest_steer.hpp"

#include <algorithm>
#include <cmath>

namespace daiagent {
namespace {

const float REACH = 1.6f;               // metres from a thing at which it can be dealt with
const float REACH_HEIGHT = 2.0f;
const float HALF_BODY = 0.5f;           // the way ends on the floor, a body has its origin above it
// Questions in a row without a way before it is believed: doors may be moving.
const int FAILURES_TO_GIVE_UP = 60;
// Three times leaves a switch as once does, so what the third time does not open stays shut.
const int MOST_USES = 3;
const int BEFORE_AGAIN = 20;            // failures: what was used may still be opening the way
const int GOAL_STANDS = 12;             // plans before the goal is used once more
const float TUNE_REACH = 0.7f;          // of a lock's range

const daigame::Usable *find(const std::vector<daigame::Usable> &all, dai_node node) {
    for (const daigame::Usable &thing : all)
        if (thing.node == node) return &thing;
    return nullptr;
}

std::vector<std::string> missing(const daigame::Usable &thing) {
    std::vector<std::string> out;
    for (const std::string &item : thing.needs)
        if (!daigame::carries(item)) out.push_back(item);
    return out;
}

std::string quoted(const std::string &name) { return "'" + name + "'"; }

// Where the player can walk to, at most `distance` metres beside it. Beside it already, he
// needs no way: a moving floor (a lift, a ship) has no map to find one on.
bool way_end(dai_node player, dai_node node, float distance, dai_vec3 *end, dai_vec3 *to) {
    dai_vec3 from{};
    if (!daigame::live_transform(player, &from, nullptr) || !daigame::live_transform(node, to, nullptr)) return false;
    if (dai_nav_reach(daigame::navigation(), from, *to, distance, end)) return true;
    *end = dai_vec3{ from.x, from.y - HALF_BODY, from.z };
    return ground_distance(from, *to) <= distance;
}

// Whoever looks through a camera sees over a table, a body looks from its middle.
float eyes_above_floor(dai_node player) {
    dai_vec3 body{}, eyes{};
    const dai_node camera = daigame::goal().eyes;
    if (camera == DAI_INVALID_NODE || !daigame::live_transform(camera, &eyes, nullptr) ||
        !daigame::live_transform(player, &body, nullptr)) return HALF_BODY;
    return HALF_BODY + eyes.y - body.y;
}

}  // namespace

bool reachable(dai_node player, dai_node node) {
    dai_vec3 end{}, to{};
    if (!way_end(player, node, REACH, &end, &to) || std::fabs(end.y - to.y) > REACH_HEIGHT) return false;
    return daigame::clear_line(dai_vec3{ end.x, end.y + eyes_above_floor(player), end.z }, node, player);
}

bool reachable(dai_node player, const daigame::Usable &thing) {
    if (thing.tune.empty()) return reachable(player, thing.node);
    dai_vec3 end{}, to{};
    return way_end(player, thing.node, (float)thing.range * TUNE_REACH, &end, &to);
}

dai_node Planner::goal_node() const {
    if (!follows_names()) return daigame::goal().objective;
    return done() ? DAI_INVALID_NODE : daigame::node_named(goals_[reached_]);
}

// Of what can be got at: first things to take, then what was used least, then what is
// nearest to the goal.
Errand Planner::detour(dai_node player, dai_node goal, int most_uses) const {
    dai_vec3 target{};
    daigame::live_transform(goal, &target, nullptr);
    const float TAKEN_FIRST = 1e6f, PER_USE = 1e4f;
    Errand best;
    float best_score = 0;
    for (const daigame::Usable &thing : daigame::usables()) {
        dai_vec3 at{};
        const bool takes = !thing.gives.empty() && !daigame::carries(thing.gives);
        const auto used = uses_.find(thing.node);
        const int uses = used == uses_.end() ? 0 : used->second;
        // What only gives has nothing more to give.
        const bool spent = uses >= most_uses || (uses > 0 && !thing.gives.empty());
        if (thing.node == goal || thing.extra || thing.hides || spent || !missing(thing).empty() ||
            !daigame::live_transform(thing.node, &at, nullptr) || !reachable(player, thing))
            continue;
        const float score = ground_distance(at, target) + PER_USE * uses - (takes ? TAKEN_FIRST : 0);
        if (best.node != DAI_INVALID_NODE && score >= best_score) continue;
        best = Errand{ thing.node, true, false, thing };
        best_score = score;
    }
    return best;
}

Errand Planner::give_up(const std::string &why) {
    if (++failures_ >= FAILURES_TO_GIVE_UP && problem_.empty()) problem_ = why;
    return Errand();
}

Errand Planner::next(dai_node player) {
    if (done() || !problem_.empty()) return Errand();
    const dai_node goal = goal_node();
    if (goal == DAI_INVALID_NODE)
        return follows_names() ? give_up("goal " + quoted(goals_[reached_]) + " is not in " +
                                         daigame::current_scene())
                               : Errand();
    const std::vector<daigame::Usable> all = daigame::usables();
    const daigame::Usable *thing = find(all, goal);
    if (thing ? missing(*thing).empty() && reachable(player, *thing) : reachable(player, goal)) {
        failures_ = 0;
        const int uses = uses_.count(goal) ? uses_[goal] : 0;
        const bool again = uses > 0 && uses < MOST_USES && ++goal_stands_ > GOAL_STANDS;
        return Errand{ goal, thing && (uses == 0 || again), true, thing ? *thing : daigame::Usable() };
    }
    const Errand other = detour(player, goal, failures_ < BEFORE_AGAIN ? 1 : MOST_USES);
    if (other.node != DAI_INVALID_NODE) {
        failures_ = 0;
        return other;
    }
    std::string why = "no way to " + quoted(daigame::node_name(goal));
    for (const daigame::Usable &locked : all)
        for (const std::string &item : missing(locked))
            why += "; " + quoted(daigame::node_name(locked.node)) + " is locked and nothing in reach gives " +
                   quoted(item);
    return give_up(why);
}

void Planner::used(const Errand &errand) {
    ++uses_[errand.node];
    goal_stands_ = 0;
    if (errand.goal) goal_reached();
}

void Planner::goal_reached() {
    if (follows_names() && !done()) ++reached_;
    failures_ = 0;
}

void Planner::scene_changed() {
    uses_.clear();
    failures_ = 0;
}

}  // namespace daiagent

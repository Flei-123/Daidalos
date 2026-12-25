#include "playtest_plan.hpp"

#include "playtest_steer.hpp"

#include <algorithm>
#include <cmath>

namespace daiagent {
namespace {

const float REACH = 1.6f;               // metres from a thing at which it can be dealt with
const float REACH_HEIGHT = 2.0f;
const float EYE = 0.5f;                 // above the floor the path ends on, plus half a body
// Questions in a row without a way before it is believed: doors may be moving.
const int FAILURES_TO_GIVE_UP = 60;

const daigame::Usable *find(const std::vector<daigame::Usable> &all, dai_node node) {
    for (const daigame::Usable &thing : all)
        if (thing.node == node) return &thing;
    return nullptr;
}

bool is_locked(const daigame::Usable &thing) { return !thing.needs.empty() && !daigame::carries(thing.needs); }

std::string quoted(const std::string &name) { return "'" + name + "'"; }

}  // namespace

bool reachable(dai_node player, dai_node node) {
    dai_vec3 from{}, to{};
    if (!daigame::live_transform(player, &from, nullptr) || !daigame::live_transform(node, &to, nullptr))
        return false;
    std::vector<dai_vec3> path;
    if (daigame::find_path(from, to, &path) == DAI_NAV_NONE) return false;
    const dai_vec3 end = path.empty() ? from : path.back();
    if (ground_distance(end, to) > REACH || std::fabs(end.y - to.y) > REACH_HEIGHT) return false;
    return daigame::clear_line(dai_vec3{ end.x, end.y + EYE, end.z }, node, player);
}

dai_node Planner::goal_node() const {
    if (!follows_names()) return daigame::goal().objective;
    return done() ? DAI_INVALID_NODE : daigame::node_named(goals_[reached_]);
}

// The nearest to the goal of what can be got at: first things to take, then
// doors and switches that open.
Errand Planner::detour(dai_node player, dai_node goal) const {
    dai_vec3 target{};
    daigame::live_transform(goal, &target, nullptr);
    Errand best;
    float best_score = 0;
    for (const daigame::Usable &thing : daigame::usables()) {
        dai_vec3 at{};
        const bool takes = !thing.gives.empty() && !daigame::carries(thing.gives);
        if (thing.node == goal || is_locked(thing) || tried_.count(thing.node) ||
            !daigame::live_transform(thing.node, &at, nullptr) || !reachable(player, thing.node))
            continue;
        const float score = ground_distance(at, target) - (takes ? 1e6f : 0);
        if (best.node != DAI_INVALID_NODE && score >= best_score) continue;
        best = Errand{ thing.node, true, false, (float)thing.hold };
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
    if (reachable(player, goal) && !(thing && is_locked(*thing))) {
        failures_ = 0;
        return Errand{ goal, thing && !tried_.count(goal), true, thing ? (float)thing->hold : 0 };
    }
    const Errand other = detour(player, goal);
    if (other.node != DAI_INVALID_NODE) {
        failures_ = 0;
        return other;
    }
    std::string why = "no way to " + quoted(daigame::node_name(goal));
    for (const daigame::Usable &locked : all)
        if (is_locked(locked))
            why += "; " + quoted(daigame::node_name(locked.node)) + " is locked and nothing in reach gives " +
                   quoted(locked.needs);
    return give_up(why);
}

void Planner::used(const Errand &errand) {
    tried_.insert(errand.node);
    if (errand.goal) goal_reached();
}

void Planner::goal_reached() {
    if (follows_names() && !done()) ++reached_;
    failures_ = 0;
}

void Planner::scene_changed() {
    tried_.clear();
    failures_ = 0;
}

}  // namespace daiagent

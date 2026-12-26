#include "playtest_caution.hpp"

#include "playtest_plan.hpp"
#include "playtest_steer.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace daiagent {
namespace {

const int LOOK_TICKS = 10;
const float WALK_NOISE = 6;                 // metres, as in kit.stride
const float NOISE_MARGIN = 2;
const float VIEW_MARGIN = 1.15f;            // it may take a step or turn a little
const float EYES = 0.5f;                    // of a creature above its origin
const float LOOK_AHEAD = 3.5f;              // metres of its own way the bot thinks about
const int SHORTEST_STAY = 120, LONGEST_STAY = 1500;     // ticks in a hiding place
const int MOST_PATIENCE = 120, NEW_PATIENCE = 180;      // looks: then it takes the risk, for a while
const float RUN_AHEAD = 1.5f;               // how much farther a creature must be from it than the bot
const float TOO_CLOSE = 2.5f;               // it hears or feels the bot whatever way it looks
const float WORTH_IT = 2;                   // metres closer to the goal a hiding place on the way must be

struct Watcher {
    daigame::Creature creature;
    dai_vec3 at;
    dai_quat facing;
    float distance;
    bool alert() const { return creature.mood == "investigate" || creature.mood == "search" || creature.mood == "chase"; }
};

float length(dai_vec3 a, dai_vec3 b) { return std::hypot(ground_distance(a, b), a.y - b.y); }

std::vector<Watcher> watchers(dai_node player, dai_vec3 here) {
    std::vector<Watcher> out;
    for (const daigame::Creature &c : daigame::creatures()) {
        Watcher w{ c, {}, {}, 0 };
        if (c.target != player || !daigame::live_transform(c.node, &w.at, &w.facing)) continue;
        w.distance = length(w.at, here);
        out.push_back(w);
    }
    return out;
}

// Whether somebody at that spot would be in its view, or so close that it does not matter.
bool watches(const Watcher &w, dai_vec3 spot, dai_node player) {
    const float distance = length(w.at, spot);
    if (distance > w.creature.sight * VIEW_MARGIN) return false;
    const float half_view = (float)w.creature.fov * 0.5f * 0.0174533f * VIEW_MARGIN;
    return (distance < TOO_CLOSE || off_heading(w.at, w.facing, spot) < half_view) &&
           daigame::clear_line(dai_vec3{ w.at.x, w.at.y + EYES, w.at.z }, spot, { w.creature.node, player });
}

// Where the bot will be after LOOK_AHEAD metres on its way.
dai_vec3 ahead(dai_vec3 from, dai_vec3 to) {
    std::vector<dai_vec3> path;
    daigame::find_path(from, to, &path);
    const float height = from.y;
    float left = LOOK_AHEAD;
    for (const dai_vec3 &p : path) {
        const float step = ground_distance(from, p);
        if (step >= left) {
            const float t = left / step;
            return dai_vec3{ from.x + (p.x - from.x) * t, height, from.z + (p.z - from.z) * t };
        }
        left -= step;
        from = p;
    }
    return dai_vec3{ from.x, height, from.z };
}

float way_to(dai_vec3 from, dai_vec3 to) {
    std::vector<dai_vec3> path;
    daigame::find_path(from, to, &path);
    float sum = 0;
    for (const dai_vec3 &p : path) { sum += length(from, p); from = p; }
    return sum;
}

// What the bot sees around it, and where it wants to go.
struct Situation {
    dai_node player;
    dai_vec3 here, goal;
    std::vector<Watcher> all;
    bool watched(dai_vec3 spot) const {
        return std::any_of(all.begin(), all.end(), [&](const Watcher &w) { return watches(w, spot, player); });
    }
    bool chased() const {
        return std::any_of(all.begin(), all.end(), [](const Watcher &w) { return w.creature.mood == "chase"; });
    }
    // The way there would lead into somebody's view.
    bool blocked(dai_vec3 to) const { return !all.empty() && watched(ahead(here, to)); }
    // The bot is there before anybody who watches it or looks for the bot.
    bool first_at(dai_vec3 place, float way) const {
        return std::none_of(all.begin(), all.end(), [&](const Watcher &w) {
            const float its_way = length(w.at, place);
            return (w.alert() || watches(w, place, player)) && (its_way < TOO_CLOSE || its_way < way * RUN_AHEAD);
        });
    }
};

Situation look_around(dai_node player, dai_node to) {
    Situation now{ player, {}, {}, {} };
    daigame::live_transform(player, &now.here, nullptr);
    if (!daigame::live_transform(to, &now.goal, nullptr)) now.goal = now.here;
    now.all = watchers(player, now.here);
    return now;
}

// The nearest one, unless there is time to think of the way on. onward: only one that
// brings the bot closer to where it wants to go, on a way nobody watches.
dai_node hiding_place(const Situation &now, bool onward) {
    dai_node best = DAI_INVALID_NODE;
    const float whole_way = onward ? way_to(now.here, now.goal) : 1e9f;
    float shortest = 1e9f;
    for (const daigame::Usable &thing : daigame::usables()) {
        dai_vec3 at{};
        if (!thing.hides || !daigame::live_transform(thing.node, &at, nullptr) || !reachable(now.player, thing)) continue;
        const float way = way_to(now.here, at), rest = now.chased() ? 0 : way_to(at, now.goal);
        if (way + rest >= shortest || !now.first_at(at, way)) continue;
        if (onward && (rest > whole_way - WORTH_IT || now.watched(at) || now.blocked(at))) continue;
        best = thing.node;
        shortest = way + rest;
    }
    return best;
}

}  // namespace

// Waiting may be for something that never happens.
bool Caution::patient() {
    if (++waited_ > MOST_PATIENCE + NEW_PATIENCE) waited_ = 0;
    return waited_ <= MOST_PATIENCE;
}

Advice Caution::advise(dai_node player, dai_node to) {
    hidden_ = 0;
    if (until_look_-- > 0) return advice_;
    until_look_ = LOOK_TICKS;
    const dai_node place = advice_.hide_in;
    advice_ = Advice();
    const Situation now = look_around(player, to);
    bool wanted = now.watched(now.here);
    for (const Watcher &w : now.all) {
        wanted = wanted || (w.alert() && w.distance < w.creature.sight);
        advice_.quiet = advice_.quiet || w.distance < WALK_NOISE * (float)w.creature.hearing + NOISE_MARGIN;
    }
    advice_.hurry = now.chased();
    advice_.quiet = advice_.quiet && !advice_.hurry;
    if (wanted) {
        advice_.hide_in = hiding_place(now, false);
        // Once on its way it goes on: turning round in front of the creature is worse.
        if (advice_.hide_in == DAI_INVALID_NODE && !advice_.hurry) advice_.hide_in = place;
    } else if (now.blocked(now.goal) && patient()) {
        advice_.hide_in = hiding_place(now, true);
        advice_.wait = advice_.hide_in == DAI_INVALID_NODE;
    }
    return advice_;
}

bool Caution::may_come_out(dai_node player, dai_node to) {
    advice_ = Advice();
    until_look_ = 0;
    if (++hidden_ < SHORTEST_STAY || hidden_ % LOOK_TICKS) return false;
    if (hidden_ > LONGEST_STAY) return true;
    const Situation now = look_around(player, to);
    return std::none_of(now.all.begin(), now.all.end(), [](const Watcher &w) { return w.alert(); }) &&
           !now.watched(now.here) && !now.blocked(now.goal);
}

}  // namespace daiagent

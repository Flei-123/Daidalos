#include "playtest_bot.hpp"

#include <cmath>

namespace daiagent {
namespace {

const float ARRIVED = 0.4f;             // metres; closer than this the bot stops steering
const float USE_DISTANCE = 1.1f;        // where it stops to use something
const float NEAR_ENOUGH = 1.8f;         // accepted when it cannot get closer, e.g. a table
const float FLY_ARRIVED = 2.0f;
const float FACING_SLACK = 0.4f;        // radians; within kit.use's aim, beyond one walk direction
const int NO_CLOSER_TICKS = 45;
const int PLAN_TICKS = 15;
const int SETTLE_TICKS = 3;             // kit.use wants the key released while it first sees a thing
const int ANSWER_TICKS = 4;             // the thing runs its behaviour within these
const int PRESS_ATTEMPTS = 4;
const int RANDOM_HOLD_TICKS = 24;
const int DETOUR_TICKS = 45;
const char *const RANDOM_KEYS[] = { "w", "a", "s", "d", "space", "shift" };

}  // namespace

const char *style_name(PlayStyle style) {
    const char *const NAMES[] = { "goal", "random", "idle" };
    return NAMES[(int)style];
}

bool style_named(const std::string &name, PlayStyle *out) {
    for (PlayStyle style : { PlayStyle::GOAL, PlayStyle::RANDOM, PlayStyle::IDLE })
        if (name == style_name(style)) { *out = style; return true; }
    return false;
}

uint32_t PlaytestBot::next() {
    noise_ ^= noise_ << 13;
    noise_ ^= noise_ >> 17;
    noise_ ^= noise_ << 5;
    return noise_;
}

Keys PlaytestBot::at_random() {
    if (until_new_random_-- > 0) return random_;
    until_new_random_ = RANDOM_HOLD_TICKS;
    random_.clear();
    for (const char *key : RANDOM_KEYS)
        if (next() % 4 == 0) random_.insert(key);
    return random_;
}

// A new scene: everything known about the old one is void, and a goal that was
// being walked up to was the passage.
void PlaytestBot::follow_scene() {
    if (scene_ == daigame::current_scene()) return;
    if (!scene_.empty()) {
        if (errand_.goal && !errand_.use) planner_.goal_reached();
        planner_.scene_changed();
    }
    scene_ = daigame::current_scene();
    errand_ = Errand();
    walker_.forget();
    until_plan_ = press_ = settle_ = attempts_ = 0;
    pressed_ = false;
}

void PlaytestBot::plan() {
    if (until_plan_-- > 0) return;
    until_plan_ = PLAN_TICKS;
    const Errand before = errand_;
    errand_ = planner_.next(daigame::goal().player);
    if (errand_.node == before.node) return;
    walker_.forget();
    closest_ = 1e9f;
    no_closer_ = settle_ = attempts_ = 0;
}

void PlaytestBot::check_press() {
    pressed_ = false;
    const daigame::Use use = daigame::last_use(errand_.node);
    if (use.seq > seen_use_) {
        Errand answered = errand_;
        answered.goal = answered.goal && !use.locked;
        planner_.used(answered);
        until_plan_ = attempts_ = 0;
        return;
    }
    if (++attempts_ < PRESS_ATTEMPTS) {
        closest_ = 1e9f;                // come at it once more
        no_closer_ = 0;
    } else if (problem_.empty()) {
        problem_ = "cannot use '" + daigame::node_name(errand_.node) + "': pressing e beside it does nothing";
    }
}

Keys PlaytestBot::press(dai_vec3 from, dai_quat facing, dai_vec3 target) {
    if (settle_ == 0 && off_heading(from, facing, target) > FACING_SLACK)
        return walk_keys(from, target, daigame::goal().facing);
    if (++settle_ <= SETTLE_TICKS) return {};
    settle_ = 0;
    seen_use_ = daigame::last_use(errand_.node).seq;
    press_ = (int)std::ceil(errand_.hold * (float)daigame::boot().tick_hz) + ANSWER_TICKS;
    return { "e" };
}

Keys PlaytestBot::deal_with(dai_vec3 from, dai_quat facing, dai_vec3 target) {
    const float distance = ground_distance(from, target);
    no_closer_ = distance < closest_ - 0.05f ? 0 : no_closer_ + 1;
    closest_ = std::fmin(closest_, distance);
    const bool stalled = no_closer_ > NO_CLOSER_TICKS && distance < NEAR_ENOUGH;
    if (errand_.use && (settle_ > 0 || distance < USE_DISTANCE || stalled)) return press(from, facing, target);
    if (!errand_.use && (distance < ARRIVED || stalled)) {
        if (errand_.goal && planner_.follows_names()) {
            planner_.goal_reached();
            errand_ = Errand();
            until_plan_ = 0;
        }
        return {};
    }
    return walker_.towards(from, target, daigame::goal().facing);
}

Keys PlaytestBot::towards_goal() {
    follow_scene();
    if (press_ > 0) {
        if (--press_ > 0) return { "e" };
        pressed_ = true;
        return {};
    }
    if (pressed_) check_press();
    plan();
    const daigame::Goal &goal = daigame::goal();
    dai_vec3 from{}, to{};
    dai_quat facing{ 0, 0, 0, 1 };
    if (!daigame::live_transform(goal.player, &from, &facing) ||
        !daigame::live_transform(errand_.node, &to, nullptr)) {
        until_plan_ = 0;
        return {};
    }
    const bool flies = goal.controls == "fly";
    if (flies && ground_distance(from, to) < FLY_ARRIVED) planner_.goal_reached();
    Keys keys = flies ? fly_keys(from, facing, to) : deal_with(from, facing, to);
    if (detour_ > 0 && press_ == 0) {
        --detour_;
        keys = { detour_left_ ? "a" : "d", "space" };
        if (detour_ > DETOUR_TICKS / 2) keys.insert("s");
    }
    return keys;
}

Keys PlaytestBot::wanted() {
    if (style_ == PlayStyle::GOAL) return towards_goal();
    if (style_ == PlayStyle::RANDOM) return at_random();
    return {};
}

bool PlaytestBot::walking() const {
    return held_.count("w") || held_.count("a") || held_.count("s") || held_.count("d");
}

void PlaytestBot::unstick() {
    if (detour_ > 0) return;
    detour_ = DETOUR_TICKS;
    detour_left_ = !detour_left_;
}

void PlaytestBot::act() {
    // game.load and game.restart rewind the tick and drop the keys we held.
    const uint64_t tick = daigame::run_tick();
    if (tick < last_tick_) held_.clear();
    last_tick_ = tick;
    const Keys keys = wanted();
    for (const std::string &key : held_)
        if (!keys.count(key)) daigame::set_key(key.c_str(), false);
    for (const std::string &key : keys)
        if (!held_.count(key)) daigame::set_key(key.c_str(), true);
    held_ = keys;
}

}  // namespace daiagent

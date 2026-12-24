#include "playtest_bot.hpp"

#include <cmath>

namespace daiagent {
namespace {

const float ARRIVED = 0.4f;            // metres; closer than this the bot stops steering
const float AIM_SLACK = 0.06f;         // radians a flyer may be off before it turns
const int RANDOM_HOLD_TICKS = 24;
const int DETOUR_TICKS = 45;
const char *const RANDOM_KEYS[] = { "w", "a", "s", "d", "space", "shift" };

std::set<std::string> walk_keys(const dai_vec3 &from, const dai_vec3 &to) {
    std::set<std::string> keys;
    const float x = to.x - from.x, z = to.z - from.z;
    if (x > ARRIVED) keys.insert("d");
    if (x < -ARRIVED) keys.insert("a");
    if (z > ARRIVED) keys.insert("s");
    if (z < -ARRIVED) keys.insert("w");
    return keys;
}

std::set<std::string> fly_keys(const dai_vec3 &from, const dai_quat &q, const dai_vec3 &to) {
    // Where the model's -Z points, as yaw and pitch (kit.fly's convention).
    const float fx = -2 * (q.x * q.z + q.w * q.y), fy = -2 * (q.y * q.z - q.w * q.x);
    const float fz = -(1 - 2 * (q.x * q.x + q.y * q.y));
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
    const float turn = std::remainder(std::atan2(-x, -z) - std::atan2(-fx, -fz), 6.28318531f);
    const float climb = std::atan2(y, std::sqrt(x * x + z * z)) - std::asin(std::fmax(-1.0f, std::fmin(1.0f, fy)));
    std::set<std::string> keys;
    if (turn > AIM_SLACK) keys.insert("a");
    if (turn < -AIM_SLACK) keys.insert("d");
    if (climb > AIM_SLACK) keys.insert("w");
    if (climb < -AIM_SLACK) keys.insert("s");
    return keys;
}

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

std::set<std::string> PlaytestBot::at_random() {
    if (until_new_random_-- > 0) return random_;
    until_new_random_ = RANDOM_HOLD_TICKS;
    random_.clear();
    for (const char *key : RANDOM_KEYS)
        if (next() % 4 == 0) random_.insert(key);
    return random_;
}

std::set<std::string> PlaytestBot::towards_goal() {
    const daigame::Goal &goal = daigame::goal();
    dai_vec3 from{}, to{};
    dai_quat facing{ 0, 0, 0, 1 };
    if (!daigame::live_transform(goal.player, &from, &facing) ||
        !daigame::live_transform(goal.objective, &to, nullptr)) return {};
    std::set<std::string> keys = goal.controls == "fly" ? fly_keys(from, facing, to) : walk_keys(from, to);
    if (detour_ > 0) {
        --detour_;
        keys = { detour_left_ ? "a" : "d", "space" };
        if (detour_ > DETOUR_TICKS / 2) keys.insert("s");
    }
    return keys;
}

std::set<std::string> PlaytestBot::wanted() {
    if (style_ == PlayStyle::GOAL) return towards_goal();
    if (style_ == PlayStyle::RANDOM) return at_random();
    return {};
}

void PlaytestBot::unstick() {
    if (detour_ > 0) return;
    detour_ = DETOUR_TICKS;
    detour_left_ = !detour_left_;
}

void PlaytestBot::act() {
    // game.load and game.restart rewind the tick and drop the keys we held.
    const uint64_t tick = dai_current_tick(daigame::world());
    if (tick < last_tick_) held_.clear();
    last_tick_ = tick;
    const std::set<std::string> keys = wanted();
    for (const std::string &key : held_)
        if (!keys.count(key)) daigame::set_key(key.c_str(), false);
    for (const std::string &key : keys)
        if (!held_.count(key)) daigame::set_key(key.c_str(), true);
    held_ = keys;
}

}  // namespace daiagent

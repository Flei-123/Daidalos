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
const float LOOK_SLACK = 0.12f;         // the same for eyes that can be aimed
const float TUNE_DISTANCE = 0.7f;       // of the lock's range
const int SETTLE_TICKS = 3;             // kit.use wants the key released while it first sees a thing
const int ANSWER_TICKS = 4;             // the thing runs its behaviour within these
const int PRESS_ATTEMPTS = 4;
// The defaults of kit.whistle: a note is long from 0.35 s on, a tune over after 1.2 s.
const int TUNE_PAUSE_TICKS = 80, SHORT_NOTE_TICKS = 5, LONG_NOTE_TICKS = 32, NOTE_GAP_TICKS = 10;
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

// Another visit to a scene: everything known about the last one is void, and a goal that
// was being walked up to was the passage.
void PlaytestBot::follow_scene() {
    if (scene_ == daigame::current_scene() && visit_ == daigame::scene_began()) return;
    if (!scene_.empty()) {
        if (scene_ != daigame::current_scene() && errand_.goal && !errand_.use) planner_.goal_reached();
        planner_.scene_changed();
    }
    scene_ = daigame::current_scene();
    visit_ = daigame::scene_began();
    errand_ = Errand();
    purpose_ = DAI_INVALID_NODE;
    walker_.forget();
    caution_.forget();
    acts_.clear();
    until_plan_ = attempts_ = 0;
    acted_ = false;
}

void PlaytestBot::plan(const Advice &advice) {
    if (advice.hide_in != DAI_INVALID_NODE) {
        if (errand_.node != advice.hide_in) take_on(Errand{ advice.hide_in, true, false, daigame::Usable() });
        until_plan_ = 0;
        return;
    }
    if (until_plan_-- > 0) return;
    until_plan_ = PLAN_TICKS;
    const Errand next = planner_.next(daigame::goal().player);
    purpose_ = next.node;
    if (next.node == errand_.node && next.use == errand_.use) return;
    take_on(next);
}

void PlaytestBot::take_on(const Errand &errand) {
    errand_ = errand;
    walker_.forget();
    closest_ = 1e9f;
    no_closer_ = attempts_ = 0;
}

void PlaytestBot::check_answer() {
    acted_ = false;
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
        problem_ = "cannot use '" + daigame::node_name(errand_.node) + "': " +
                   (errand_.thing.tune.empty() ? "pressing " + errand_.thing.key + " beside it does nothing"
                                               : "it does not answer to its tune");
    }
}

// What was begun is carried out before anything else is thought about.
Hands PlaytestBot::carry_on() {
    Act &now = acts_.front();
    const Hands hands{ now.keys, 0, 0 };
    if (--now.ticks <= 0) acts_.pop_front();
    acted_ = acts_.empty();
    return hands;
}

Hands PlaytestBot::begin(std::deque<Act> acts) {
    acts_ = std::move(acts);
    seen_use_ = daigame::last_use(errand_.node).seq;
    return carry_on();
}

// Its key, for as long as the thing wants it held.
Hands PlaytestBot::press_key() {
    const int held = (int)std::ceil(errand_.thing.hold * daigame::boot().tick_hz) + ANSWER_TICKS;
    return begin({ { {}, SETTLE_TICKS }, { { errand_.thing.key }, held }, { {}, 1 } });
}

Hands PlaytestBot::press(const Body &body) {
    const daigame::Goal &goal = daigame::goal();
    if (goal.controls == "look") {
        Hands hands;
        if (look_towards(body.eyes, body.target, goal, &hands) > LOOK_SLACK) return hands;
    } else if (off_heading(body.from, body.facing, body.target) > FACING_SLACK) {
        return { walk_keys(body.from, body.target, goal.facing) };
    }
    return press_key();
}

Hands PlaytestBot::play_tune() {
    std::deque<Act> acts = { { {}, TUNE_PAUSE_TICKS } };
    for (char note : errand_.thing.tune) {
        acts.push_back({ { errand_.thing.key }, note == 'l' ? LONG_NOTE_TICKS : SHORT_NOTE_TICKS });
        acts.push_back({ {}, NOTE_GAP_TICKS });
    }
    return begin(std::move(acts));
}

Hands PlaytestBot::go(const Body &body, const Advice &advice) {
    const daigame::Goal &goal = daigame::goal();
    if (advice.wait) return {};
    Hands hands{ walker_.towards(body.from, body.target, goal.facing) };
    if (goal.controls == "look") {      // eyes on the way, level
        const dai_vec3 ahead = walker_.heading(body.target);
        look_towards(body.eyes, dai_vec3{ ahead.x, body.eyes.y, ahead.z }, goal, &hands);
    }
    if (advice.quiet) hands.keys.insert("c");
    if (advice.hurry) hands.keys.insert("shift");
    return hands;
}

Hands PlaytestBot::deal_with(const Body &body, const Advice &advice) {
    const float distance = ground_distance(body.from, body.target);
    const bool gained = distance < closest_ - 0.05f;        // since the last gain: one tick of a slow walk is less
    no_closer_ = gained ? 0 : no_closer_ + 1;
    if (gained) closest_ = distance;
    const bool stalled = no_closer_ > NO_CLOSER_TICKS && distance < NEAR_ENOUGH;
    if (errand_.use && !errand_.thing.tune.empty() && distance < errand_.thing.range * TUNE_DISTANCE) return play_tune();
    if (errand_.use && errand_.thing.tune.empty() && (distance < USE_DISTANCE || stalled)) return press(body);
    if (!errand_.use && (distance < ARRIVED || stalled)) {
        if (errand_.goal && planner_.follows_names()) {
            planner_.goal_reached();
            errand_ = Errand();
            until_plan_ = 0;
        }
        return {};
    }
    return go(body, advice);
}

// In a hiding place, which it leaves when nobody watches, in a seat, which it leaves at once,
// or on a ride, which ends by itself.
Hands PlaytestBot::sit(dai_node holder, dai_node player) {
    for (const daigame::Usable &thing : daigame::usables()) {
        if (thing.node != holder || (thing.hides && !caution_.may_come_out(player, purpose_))) continue;
        errand_ = Errand{ holder, true, false, thing };
        return press_key();
    }
    return {};
}

bool PlaytestBot::look_at_itself(Body *body) const {
    const daigame::Goal &goal = daigame::goal();
    if (!daigame::live_transform(goal.player, &body->from, &body->facing)) return false;
    if (goal.eyes == DAI_INVALID_NODE || !daigame::live_transform(goal.eyes, &body->eyes, nullptr)) body->eyes = body->from;
    return true;
}

Hands PlaytestBot::towards_goal() {
    follow_scene();
    if (!acts_.empty()) return carry_on();
    if (acted_) check_answer();
    const daigame::Goal &goal = daigame::goal();
    if (goal.controls == "held") return sit(daigame::held_by(), goal.player);
    const Advice advice = caution_.advise(goal.player, purpose_);
    plan(advice);
    Body body;
    if (!look_at_itself(&body) || !daigame::live_transform(errand_.node, &body.target, nullptr)) {
        until_plan_ = 0;
        return {};
    }
    const bool flies = goal.controls == "fly";
    if (flies && ground_distance(body.from, body.target) < FLY_ARRIVED) planner_.goal_reached();
    Hands hands = flies ? Hands{ fly_keys(body.from, body.facing, body.target) } : deal_with(body, advice);
    if (detour_ > 0 && acts_.empty()) {
        --detour_;
        hands.keys = { detour_left_ ? "a" : "d", "space" };
        if (detour_ > DETOUR_TICKS / 2) hands.keys.insert("s");
    }
    return hands;
}

Hands PlaytestBot::wanted() {
    if (style_ == PlayStyle::GOAL) return towards_goal();
    if (style_ == PlayStyle::RANDOM) return { at_random() };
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
    const Hands hands = wanted();
    for (const std::string &key : held_)
        if (!hands.keys.count(key)) daigame::set_key(key.c_str(), false);
    for (const std::string &key : hands.keys)
        if (!held_.count(key)) daigame::set_key(key.c_str(), true);
    held_ = hands.keys;
    // The movement of a mouse holds until the next one.
    if (hands.mouse_x != mouse_x_ || hands.mouse_y != mouse_y_) daigame::set_mouse(hands.mouse_x, hands.mouse_y, 0);
    mouse_x_ = hands.mouse_x;
    mouse_y_ = hands.mouse_y;
}

}  // namespace daiagent

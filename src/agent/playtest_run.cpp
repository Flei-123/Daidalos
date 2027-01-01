#include "playtest_run.hpp"

#include "playtest_milestones.hpp"

#include "text_file.hpp"

#include <cmath>

namespace daiagent {
namespace {

const uint64_t STUCK_WINDOW = 90;       // ticks
const float STUCK_DISTANCE = 0.5f;      // metres moved within the window
const int STUCK_REPORT_AFTER = 4;       // windows in a row, detours included
const uint64_t PICTURE_EVERY = 30;

// Watches whether the player gets anywhere while the bot pushes.
class StuckWatch {
public:
    // True at the end of each window in which the player stayed where it was.
    bool check(uint64_t tick, bool pushing) {
        dai_vec3 at{};
        if (!daigame::live_transform(daigame::goal().player, &at, nullptr)) return false;
        pushed_ = pushed_ && pushing;
        if (tick < start_ + STUCK_WINDOW) return false;
        const float x = at.x - from_.x, y = at.y - from_.y, z = at.z - from_.z;
        const bool stuck = pushed_ && std::sqrt(x * x + y * y + z * z) < STUCK_DISTANCE;
        from_ = at;
        start_ = tick;
        pushed_ = true;
        windows_ = stuck ? windows_ + 1 : 0;
        return stuck;
    }
    int windows() const { return windows_; }

private:
    dai_vec3 from_{};
    uint64_t start_ = 0;
    bool pushed_ = false;
    int windows_ = 0;
};

void report_errors(PlayStyle style, Findings &findings) {
    const Json errors = new_errors();
    if (errors.size()) findings.add("script_error", style, errors.dump());
}

}  // namespace

void Findings::add(const char *kind, PlayStyle style, const std::string &message) {
    Json item = Json::object();
    item.set("kind", kind).set("style", style_name(style)).set("tick", current_tick()).set("message", message);
    if (!out_dir_.empty()) {
        const std::string name = out_dir_ + "/" + std::to_string(++count_) + "-" + kind + "-" + style_name(style);
        if (write_text(name + ".state.json", daigame::save_state())) item.set("state", name + ".state.json");
        const std::string picture = name + ".png";
        if (daigame::renderer() && daigame::render_frame(daigame::game_camera(), 1.0f, true, true) &&
            dai_render_write_png(daigame::renderer(), picture.c_str()) == DAI_OK)
            item.set("picture", picture);
    }
    list_.push(item);
}

Result play_through(const PlaytestSetup &setup, PlayStyle style, Findings &findings, Playthrough *out) {
    Result result = start_session(setup.ref, setup.seed, setup.width, setup.height);
    if (!result.ok) return result;
    PerfProbe probe;
    result = probe.load_budget(setup.ref);
    if (!result.ok) return result;

    PlaytestBot bot(style, setup.seed, setup.goals);
    StuckWatch watch;
    Milestones milestones(setup.out_dir);
    std::set<std::string> reported;
    bool knows_goal = false;                // every scene says it again, in its first frame
    for (uint64_t frame = 0; frame < setup.max_ticks; ++frame) {
        if (daigame::goal().outcome != daigame::Outcome::RUNNING) break;
        bot.act();
        daigame::step();
        knows_goal = knows_goal || (daigame::goal().player != DAI_INVALID_NODE &&
                                    (!setup.goals.empty() || daigame::goal().objective != DAI_INVALID_NODE));
        report_errors(style, findings);
        if (style == PlayStyle::GOAL) milestones.watch(current_tick());
        if (!bot.problem().empty()) {
            findings.add("unreachable", style, bot.problem());
            break;
        }
        if (bot.planner().done()) break;
        if (watch.check(frame, bot.walking())) {
            bot.unstick();
            if (style == PlayStyle::GOAL && watch.windows() == STUCK_REPORT_AFTER)
                findings.add("stuck", style, "the player does not get away from this spot" +
                             (bot.heading_for().empty() ? "" : ", heading for '" + bot.heading_for() + "'"));
        }
        if (!probe.has_budget() || frame % PICTURE_EVERY || !probe.frame()) continue;
        for (const std::string &line : probe.over())
            if (reported.insert(line.substr(0, line.find(' '))).second)
                findings.add("over_budget", style, line);
    }
    const daigame::Goal &goal = daigame::goal();
    out->milestones = milestones.list();
    out->outcome = goal.outcome;
    out->reason = goal.reason;
    out->progress = goal.progress;
    out->ticks = current_tick();
    out->knows_goal = knows_goal;
    out->goals_reached = bot.planner().reached();
    out->goals_done = style == PlayStyle::GOAL && bot.planner().done();
    const bool succeeded = goal.outcome == daigame::Outcome::WON ||
                           (out->goals_done && goal.outcome != daigame::Outcome::LOST);
    if (style == PlayStyle::GOAL && !succeeded && out->knows_goal && bot.problem().empty())
        findings.add("too_hard", style, goal.outcome == daigame::Outcome::LOST
                         ? "the bot heading for the objective loses: " + goal.reason
                         : "the bot heading for the objective never wins");
    if (style != PlayStyle::GOAL && goal.outcome == daigame::Outcome::WON)
        findings.add("too_easy", style, std::string("won by playing '") + style_name(style) + "'");
    return Result();
}

}  // namespace daiagent

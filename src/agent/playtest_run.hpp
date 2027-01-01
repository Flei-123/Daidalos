// One playthrough by the bot and what it found on the way.
#ifndef DAI_AGENT_PLAYTEST_RUN_HPP
#define DAI_AGENT_PLAYTEST_RUN_HPP

#include "perf_probe.hpp"
#include "playtest_bot.hpp"

#include <set>
#include <string>
#include <vector>

namespace daiagent {

struct PlaytestSetup {
    SceneRef ref;
    uint32_t seed = 1;
    uint64_t max_ticks = 3600;
    std::string out_dir;            // pictures and state files of findings
    std::vector<std::string> goals; // node names in order; empty: game.objective
    int width = 640, height = 360;  // of the pictures
};

// Findings carry kind, style, tick, message and, with out_dir, a picture and a
// state file that state.load resumes from.
class Findings {
public:
    explicit Findings(const std::string &out_dir) : out_dir_(out_dir) {}
    void add(const char *kind, PlayStyle style, const std::string &message);
    const Json &list() const { return list_; }

private:
    std::string out_dir_;
    Json list_ = Json::array();
    int count_ = 0;
};

struct Playthrough {
    daigame::Outcome outcome = daigame::Outcome::RUNNING;
    std::string reason;
    double progress = 0;
    uint64_t ticks = 0;
    bool knows_goal = false;        // there is a player and something to head for
    daijson::Json milestones = daijson::Json::array();
    size_t goals_reached = 0;
    bool goals_done = false;        // every named goal dealt with
};

Result play_through(const PlaytestSetup &setup, PlayStyle style, Findings &findings, Playthrough *out);

}  // namespace daiagent

#endif

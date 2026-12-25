// The playtest bot's hands: which keys it holds on the next tick.
#ifndef DAI_AGENT_PLAYTEST_BOT_HPP
#define DAI_AGENT_PLAYTEST_BOT_HPP

#include "playtest_plan.hpp"
#include "playtest_steer.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace daiagent {

// GOAL heads for the goals, RANDOM mashes keys, IDLE touches nothing.
enum class PlayStyle { GOAL, RANDOM, IDLE };
const char *style_name(PlayStyle style);
bool style_named(const std::string &name, PlayStyle *out);

class PlaytestBot {
public:
    // `goals`: node names to deal with in order; empty follows game.objective().
    PlaytestBot(PlayStyle style, uint32_t seed, const std::vector<std::string> &goals)
        : style_(style), noise_(seed ? seed : 1u), planner_(goals) {}
    // Presses and releases keys for this tick, through the recorded input path.
    void act();
    bool walking() const;
    // The player has not moved for a while: jump and try a way round.
    void unstick();

    const Planner &planner() const { return planner_; }
    // Why the goal cannot be had; empty while there is hope.
    std::string problem() const { return problem_.empty() ? planner_.problem() : problem_; }
    std::string heading_for() const { return daigame::node_name(errand_.node); }

private:
    Keys wanted();
    Keys towards_goal();
    Keys deal_with(dai_vec3 from, dai_quat facing, dai_vec3 target);
    Keys press(dai_vec3 from, dai_quat facing, dai_vec3 target);
    void check_press();
    void plan();
    void follow_scene();
    Keys at_random();
    uint32_t next();

    PlayStyle style_;
    uint32_t noise_;
    Planner planner_;
    Walker walker_;
    Errand errand_;
    std::string scene_, problem_;
    uint64_t last_tick_ = 0;
    Keys held_, random_;
    int until_new_random_ = 0;
    int detour_ = 0;
    bool detour_left_ = false;

    int until_plan_ = 0;
    int no_closer_ = 0;                 // ticks without getting nearer
    float closest_ = 0;
    int settle_ = 0;                    // ticks standing still before the key goes down
    int press_ = 0;                     // ticks the use key is still held
    bool pressed_ = false;              // waiting for the thing's answer
    int attempts_ = 0;
    uint64_t seen_use_ = 0;
};

}  // namespace daiagent

#endif

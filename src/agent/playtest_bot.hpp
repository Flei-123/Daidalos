// The playtest bot's hands: which keys it holds on the next tick.
#ifndef DAI_AGENT_PLAYTEST_BOT_HPP
#define DAI_AGENT_PLAYTEST_BOT_HPP

#include "game.hpp"

#include <cstdint>
#include <set>
#include <string>

namespace daiagent {

// GOAL heads for game.objective, RANDOM mashes keys, IDLE touches nothing.
enum class PlayStyle { GOAL, RANDOM, IDLE };
const char *style_name(PlayStyle style);
bool style_named(const std::string &name, PlayStyle *out);

class PlaytestBot {
public:
    PlaytestBot(PlayStyle style, uint32_t seed) : style_(style), noise_(seed ? seed : 1u) {}
    // Presses and releases keys for this tick, through the recorded input path.
    void act();
    bool moving() const { return !held_.empty(); }
    // The player has not moved for a while: jump and try a way round.
    void unstick();

private:
    std::set<std::string> wanted();
    std::set<std::string> towards_goal();
    std::set<std::string> at_random();
    uint32_t next();

    PlayStyle style_;
    uint32_t noise_;
    uint64_t last_tick_ = 0;
    std::set<std::string> held_, random_;
    int until_new_random_ = 0;
    int detour_ = 0;
    bool detour_left_ = false;
};

}  // namespace daiagent

#endif

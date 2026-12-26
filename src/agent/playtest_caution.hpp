// What the playtest bot does about creatures that look for the player (kit.enemy):
// goes quietly where one could hear it, waits or goes from one hiding place to the next
// where its way would lead into the view of one, hides from one that is after it or about
// to see it, runs without a place to hide.
#ifndef DAI_AGENT_PLAYTEST_CAUTION_HPP
#define DAI_AGENT_PLAYTEST_CAUTION_HPP

#include "game.hpp"

namespace daiagent {

struct Advice {
    bool quiet = false, hurry = false, wait = false;
    dai_node hide_in = DAI_INVALID_NODE;
};

class Caution {
public:
    // Once per tick; `to` is where the bot is heading.
    Advice advise(dai_node player, dai_node to);
    // For a bot in a hiding place, once per tick: nobody looks for it, this way or along its
    // way on.
    bool may_come_out(dai_node player, dai_node to);
    void forget() { *this = Caution(); }

private:
    bool patient();

    Advice advice_;
    int until_look_ = 0;
    int hidden_ = 0;                        // ticks
    int waited_ = 0;                        // looks in a row
};

}  // namespace daiagent

#endif

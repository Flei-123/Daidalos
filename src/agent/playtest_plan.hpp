// What the goal seeking bot deals with next: the goal itself, or, while the way
// is shut, something it can use or take that may open it.
#ifndef DAI_AGENT_PLAYTEST_PLAN_HPP
#define DAI_AGENT_PLAYTEST_PLAN_HPP

#include "game.hpp"

#include <set>
#include <string>
#include <vector>

namespace daiagent {

struct Errand {
    dai_node node = DAI_INVALID_NODE;       // DAI_INVALID_NODE: nothing to do
    bool use = false;                       // press the use key there, else walk up to it
    bool goal = false;                      // it is the goal itself
    float hold = 0;                         // seconds the key must be held
};

class Planner {
public:
    // Goals by node name, one after another; without any the game's
    // game.objective() leads.
    explicit Planner(std::vector<std::string> goals) : goals_(std::move(goals)) {}
    Errand next(dai_node player);
    void used(const Errand &errand);        // it answered, or never will
    void goal_reached();
    void scene_changed();

    bool follows_names() const { return !goals_.empty(); }
    bool done() const { return follows_names() && reached_ >= goals_.size(); }
    size_t reached() const { return reached_; }
    // Set once, when nothing can be done about the current goal.
    const std::string &problem() const { return problem_; }

private:
    dai_node goal_node() const;
    Errand detour(dai_node player, dai_node goal) const;
    Errand give_up(const std::string &why);

    std::vector<std::string> goals_;
    size_t reached_ = 0;
    // Answered once: using it again would undo it (a door closes, a lever falls back).
    std::set<dai_node> tried_;
    int failures_ = 0;
    std::string problem_;
};

// The walkable way from the player up to a node; false when it ends out of reach
// of it or behind a wall.
bool reachable(dai_node player, dai_node node);

}  // namespace daiagent

#endif

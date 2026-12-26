// Directions into keys for the playtest bot, the conventions of kit.walk and
// kit.fly (include/kit/motion.inl).
#ifndef DAI_AGENT_PLAYTEST_STEER_HPP
#define DAI_AGENT_PLAYTEST_STEER_HPP

#include "game.hpp"

#include <set>
#include <string>

namespace daiagent {

using Keys = std::set<std::string>;
// What the bot does with its hands on one tick; the mouse in pixels.
struct Hands {
    Keys keys;
    double mouse_x = 0, mouse_y = 0;
};

float ground_distance(dai_vec3 a, dai_vec3 b);
// Walk keys towards `to`; `facing` is where "w" leads (kit.walk's opts.facing).
Keys walk_keys(dai_vec3 from, dai_vec3 to, double facing);
Keys fly_keys(dai_vec3 from, dai_quat rotation, dai_vec3 to);
// Turns a mouse look (kit.firstPerson) towards `to`, as fast as a hand does. Answers how
// many radians are left.
float look_towards(dai_vec3 from, dai_vec3 to, const daigame::Goal &goal, Hands *hands);
// Radians between where a body's -Z points and the way to `to`, seen from above.
float off_heading(dai_vec3 from, dai_quat rotation, dai_vec3 to);

// Follows the walkable ground (src/nav/) to a point, asking again as doors move.
class Walker {
public:
    Keys towards(dai_vec3 from, dai_vec3 to, double facing);
    // The next corner of that way, `to` without one.
    dai_vec3 heading(dai_vec3 to) const { return points_.empty() ? to : points_[next_]; }
    void forget() { age_ = 0; points_.clear(); }

private:
    std::vector<dai_vec3> points_;
    dai_vec3 goal_{};
    size_t next_ = 0;
    int age_ = 0;
};

}  // namespace daiagent

#endif

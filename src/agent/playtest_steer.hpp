// Directions into keys for the playtest bot, the conventions of kit.walk and
// kit.fly (include/kit/motion.inl).
#ifndef DAI_AGENT_PLAYTEST_STEER_HPP
#define DAI_AGENT_PLAYTEST_STEER_HPP

#include "game.hpp"

#include <set>
#include <string>

namespace daiagent {

using Keys = std::set<std::string>;

float ground_distance(dai_vec3 a, dai_vec3 b);
// Walk keys towards `to`; `facing` is where "w" leads (kit.walk's opts.facing).
Keys walk_keys(dai_vec3 from, dai_vec3 to, double facing);
Keys fly_keys(dai_vec3 from, dai_quat rotation, dai_vec3 to);
// Radians between where a body's -Z points and the way to `to`, seen from above.
float off_heading(dai_vec3 from, dai_quat rotation, dai_vec3 to);

// Follows the walkable ground (src/nav/) to a point, asking again as doors move.
class Walker {
public:
    Keys towards(dai_vec3 from, dai_vec3 to, double facing);
    void forget() { age_ = 0; points_.clear(); }

private:
    std::vector<dai_vec3> points_;
    dai_vec3 goal_{};
    size_t next_ = 0;
    int age_ = 0;
};

}  // namespace daiagent

#endif

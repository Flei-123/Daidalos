// Cameras that follow a node (cam.follow, cam.move, cam.frame), so nobody works
// out rail metres by hand. docs/FILM.md.
#ifndef DAI_FILM_FOLLOW_HPP
#define DAI_FILM_FOLLOW_HPP

#include "game.hpp"

#include <deque>
#include <string>
#include <vector>

namespace daifilm {

enum class Move { CHASE, LOW, FLYBY, IMPACT };

// false: no move of that name.
bool move_named(const std::string &name, Move *out);
std::vector<std::string> comma_names(const std::string &list);

// What the follow camera knows at one moment.
struct Follow {
    dai_vec3 subject{};             // the followed node now
    dai_vec3 heading{ 0, 0, 1 };    // the way it travels, level, unit length
    dai_vec3 anchor{};              // where it is in the middle of the shot, for cameras that stay put
    float jolt = 0;                 // metres of shake from touches near it
    std::vector<dai_vec3> others;   // cam.frame: what has to stay in the picture
};

// Distances of a move, and what a shot may say instead.
struct FollowOffsets {
    float radius, angle, height, lens;
};
FollowOffsets offsets_of(Move move);

// Sets eye and target of the camera. `angle` degrees: 0 behind, 90 to the right.
void place_follow_camera(Move move, const Follow &follow, const FollowOffsets &offsets, daigame::Camera *camera);
// Widens the lens, then steps back, until subject and others fit.
void keep_in_picture(const Follow &follow, float aspect, daigame::Camera *camera);

// The history of the followed node over one take. Sampled once per tick, so
// jumping to a moment and playing up to it see the same past.
class Trail {
public:
    void clear() { *this = Trail(); }
    void sample(dai_vec3 position, const std::vector<daigame::Heard> &heard, double seconds);
    dai_vec3 heading() const { return heading_; }
    float jolt(double seconds) const;

private:
    std::deque<dai_vec3> past_;
    std::vector<std::pair<double, float>> blows_;      // when, how strong
    dai_vec3 heading_{ 0, 0, 1 };
};

}  // namespace daifilm

#endif

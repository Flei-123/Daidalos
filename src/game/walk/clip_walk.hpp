// Figures that play a walk clip: the clip follows the way the node has really gone, a stop
// ends in a closing step, and every foot that comes down is heard.
#ifndef DAI_GAME_CLIP_WALK_HPP
#define DAI_GAME_CLIP_WALK_HPP

#include "../../figure/stride.hpp"
#include "../pose_mix.hpp"

#include "dai_doc.h"
#include "dai_gltf.h"

#include <map>
#include <vector>

namespace daigame {

struct ClipWalk {
    int clip = -1;                      // the last clip with a travel speed, -1 = none yet
    daifigure::Walk walk;
    double at = 0;                      // land seconds of its last tick
    dai_vec3 last{};                    // where the node was then
    bool placed = false;
    int playing = -1;                   // what the node played at that tick
    std::vector<uint8_t> feet;          // footfall_mask() of `playing`
    uint8_t down = 0;                   // planted feet at that tick
    double landed[2] = { -1e9, -1e9 };
};

using ClipWalks = std::map<dai_node, ClipWalk>;

// The m/s a clip has to travel with, 0 for one made to stand.
float travel_speed(const dai_model *model, int clip);

// Once per tick, after the scripts chose clips and places.
void update_walks(double dt);

// The clip time and mix to show a node with at `moment`. True: `trs` holds the finished pose
// (a stop or a start), false: sample `clip` at `seconds` with `mix` as usual.
bool walk_pose(dai_node node, dai_model *model, int clip, float *seconds, ClipMix *mix, double moment,
               std::vector<float> *trs);

}  // namespace daigame

#endif

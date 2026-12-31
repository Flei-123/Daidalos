// Figures that play a clip: a walk follows the way the node has really gone, a stop ends in
// a closing step, planted feet stay where they came down, and every footfall is heard.
#ifndef DAI_GAME_CLIP_WALK_HPP
#define DAI_GAME_CLIP_WALK_HPP

#include "clip_gait.hpp"

#include "../../figure/foot_lock.hpp"
#include "../../figure/stride.hpp"
#include "../pose_mix.hpp"
#include "../face/game_faces.hpp"

#include "dai_doc.h"

#include <map>
#include <vector>

namespace daigame {

const int MOST_LEGS = 4;

struct ClipWalk {
    int clip = -1;                      // the last clip with a travel speed, -1 = none yet
    daifigure::Walk walk;
    double at = 0;                      // land seconds of its last tick
    dai_vec3 last{};                    // where the node was then
    bool placed = false;
    bool author_paces = false;          // kit.clip speed on a node that has not travelled
    int playing = -1;                   // what the node played at that tick
    std::vector<uint8_t> feet;          // contacts of `playing`
    uint8_t down = 0;                   // planted feet at that tick
    double landed[2] = { -1e9, -1e9 };
    daifigure::FootLock locks[MOST_LEGS];
    float rise_x = 0, rise_z = 0;       // slope of the way it goes, m per m: where the floor is under a foot
    std::vector<daifigure::FootShift> stopped;  // how the feet stood off their clip, model units
};

using ClipWalks = std::map<dai_node, ClipWalk>;

// The model units per second a clip has to travel with, 0 for one made to stand.
float travel_speed(dai_model *model, int clip);

// Once per tick, after the scripts chose clips and places.
void update_walks(double dt);

// The clip time, the mix and the feet of a node at `moment`. True: `trs` holds the finished
// pose, false: sample `clip` at `seconds` with `mix` as usual.
bool walk_pose(dai_node node, dai_model *model, int clip, const Stand &stand, float *seconds, ClipMix *mix,
               double moment, std::vector<float> *trs);

// The clip a figure stands in: "idle..." without travel, -1 = its model has none.
int stand_clip(dai_model *model);

// walk_pose without the foot locks, and whether a closing step is under way.
bool stride_pose(const ClipWalk &w, dai_model *model, int clip, float *seconds, ClipMix *mix, double moment,
                 std::vector<float> *trs);
bool closing(const ClipWalk &w, dai_model *model);

}  // namespace daigame

#endif

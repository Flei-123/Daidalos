// A long joint chain that goes somewhere (an arm, a vine, a tentacle). Every behaviour
// only says which way each segment would like to point; a position based pass then
// keeps the lengths, the bend limit and the scene's shapes. A pure function of the
// state and the fixed step, so replays move the same way.
#pragma once

#include "gait.hpp"
#include "solids.hpp"

#include <vector>

namespace daifigure {

enum class Want { idle = 0, reach, wrap, retract, path };
const int WANT_COUNT = 5;

struct ChainShape {
    std::vector<float> length;      // m, one per segment
    std::vector<float> radius;      // m, one per point (segments + 1)
    float max_bend = 0.5f;          // rad between neighbouring segments
};

// Few joints have to bend further each to make the same curl.
inline float tentacle_bend(size_t joints) { return std::max(0.45f, std::min(0.8f, 13.0f / std::max<size_t>(joints, 1))); }

struct Post {
    dai_vec3 centre{ 0, 0, 0 };
    float radius = 0.2f;
    float pitch = 0;                // m per turn, 0: the coils lie close
};

struct Order {
    Want want = Want::idle;
    dai_vec3 target{ 0, 0, 0 };     // Want::reach
    Post post;                      // Want::wrap
    std::vector<dai_vec3> path;     // Want::path: control points of a curve that starts at the root
    bool exact = false;             // Want::path: on the curve at once, a rig instead of something alive
    float sway = 1;                 // strength of the idle wave
    float speed = 2.5f;             // m/s no point outruns
};

// Where the chain grows from: `along` its first segment, `side` any direction across.
struct Base {
    dai_vec3 position{ 0, 0, 0 };
    dai_vec3 along{ 0, 1, 0 };
    dai_vec3 side{ 1, 0, 0 };
};

struct TentacleState {
    std::vector<dai_vec3> point;    // world, segments + 1; empty before the first step
    std::vector<float> weight;      // WANT_COUNT per segment, the wave from root to tip
    dai_vec3 target{ 0, 0, 0 };     // eased towards the order's
    dai_vec3 bulge{ 1, 0, 0 };      // where a slack reach bows; kept so it never flips
    Post post;                      // of the last wrap, still needed while letting go
    std::vector<dai_vec3> path;     // of the last path order, likewise
    float turning = 1;              // which way round the post, fixed when the wrap starts
    float loose = 0;                // 0 gripping .. 1 opened before letting go
    Want want = Want::idle;
    dai_vec3 base{ 0, 0, 0 };
    double time = 0;
    float phase = 0;                // set by the host so that neighbours do not move as one
};

struct Obstacles {
    Solids solids;
    Ground ground;                  // may be empty
};

// Unit direction per segment.
using Directions = std::vector<dai_vec3>;

void tentacle_step(const ChainShape &shape, const Base &base, const Order &order, const Obstacles &obstacles,
                   float dt, TentacleState *state);

// The directions the behaviour would have now.
void wanted_directions(Want want, const ChainShape &shape, const Base &base, const Order &order,
                       const TentacleState &state, Directions *out);

// Takes points that were pulled towards a goal back inside every limit. A segment turns
// at most `turn` (rad) from where it was in `old`, contacts aside;
// no point ends further than `most` from where it was.
void tentacle_solve(const ChainShape &shape, const Base &base, const Obstacles &obstacles,
                    const std::vector<dai_vec3> &old, float turn, float most, std::vector<dai_vec3> *point);

// The deepest any point or segment middle sits in an obstacle, m.
float tentacle_depth(const ChainShape &shape, const Obstacles &obstacles, const std::vector<dai_vec3> &point);

}  // namespace daifigure

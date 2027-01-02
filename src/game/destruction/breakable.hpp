// Structures that break while the game runs: nodes whose children are the pieces
// (docs/DESTRUCTION.md).
#ifndef DAI_GAME_DESTRUCTION_BREAKABLE_HPP
#define DAI_GAME_DESTRUCTION_BREAKABLE_HPP

#include "rubble.hpp"
#include "support.hpp"

#include "dai_doc.h"
#include "dai_scene.h"

#include <deque>
#include <vector>

namespace daigame {

struct BreakPiece {
    dai_node node = DAI_INVALID_NODE;
    dai_entity entity = DAI_INVALID_ENTITY;
    dai_body fixed = DAI_INVALID_BODY;   // its collider while it stands
    int chunk = -1;                      // what it rides on once it fell
    bool plain = false;                  // a bare box, which can be shown cracked
};

struct Structure {
    daidestruct::Frame frame;
    std::vector<BreakPiece> pieces;
    bool disturbed = false;              // something is missing, ask the solver again
    dai_node dust = DAI_INVALID_NODE;    // emitter its clouds are copied from, or the built-in one
};

// Pieces that fall as one body.
struct Chunk {
    dai_body body = DAI_INVALID_BODY;
    int structure = 0;
    std::vector<uint32_t> pieces;
    std::vector<daidestruct::Piece> local;   // each piece in the body's frame
    dai_vec3 velocity{};                 // of the last tick, to feel impacts
    int still = 0;                       // ticks at rest
    bool resting = false;                // static by now
};

struct FallingPieces {
    int structure = 0;
    std::vector<uint32_t> pieces;
    std::vector<daidestruct::Piece> at;  // where each of them is in the world
    dai_vec3 velocity{}, spin{};
    dai_vec3 away_from{};                // pieces of a blast are thrown off this point
    float thrown = 0;
};

struct DestructionRun {
    std::vector<Structure> structures;
    std::vector<Chunk> chunks;
    std::deque<FallingPieces> waiting;   // one body per tick, so no tick pays for a whole collapse
    uint32_t ticks = 0, fallen = 0, crumbled = 0, bodies = 0, clouds = 0;
    RubbleRun rubble;
};

// The pieces are the children of `root` that have no physics of their own.
int make_breakable(dai_node root, float reserve, float span, dai_node dust);
// A blow: pieces within `radius` are thrown off at `speed`, the innermost are crushed.
int hit_breakables(dai_vec3 at, float radius, float speed);
void update_destruction(double dt);

}  // namespace daigame

#endif

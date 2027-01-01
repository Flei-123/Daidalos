#include "debris.hpp"

#include "../game_state.hpp"

namespace daigame {
namespace {

const uint32_t PIECES_PER_PUFF = 4;

void drop_collider(BreakPiece &piece) {
    if (piece.fixed != DAI_INVALID_BODY) dai_body_destroy(state().world, piece.fixed);
    piece.fixed = DAI_INVALID_BODY;
}

}  // namespace

void crumble(Structure &s, uint32_t piece) {
    DestructionRun &run = state().run.destruction;
    s.frame.remove(piece);
    drop_collider(s.pieces[piece]);
    dai_scene_set_visible(state().scene, s.pieces[piece].entity, 0);
    if (run.crumbled++ % PIECES_PER_PUFF == 0) game_burst("dust", s.frame.piece(piece).center);
}

// It stays in the picture until its chunk gets a body. Its collider goes at once:
// chunks born inside standing ones would be thrown out like shells.
void release(Structure &s, FallingPieces falling) {
    for (uint32_t i : falling.pieces) {
        s.frame.remove(i);
        drop_collider(s.pieces[i]);
        falling.at.push_back(s.frame.piece(i));
    }
    state().run.destruction.waiting.push_back(std::move(falling));
}

}  // namespace daigame

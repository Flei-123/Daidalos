#include "debris.hpp"

#include "rubble_meshes.hpp"

#include "../game_state.hpp"

#include <algorithm>

namespace daigame {
namespace {

const uint32_t PIECES_PER_CLOUD = 5;
const int BITS_OF_A_CRUSHED = 5, BITS_OF_A_LOOSE = 2;
const float BIT_OF_PIECE = 0.3f;     // largest bit, in the piece's longest half

void drop_collider(BreakPiece &piece) {
    if (piece.fixed != DAI_INVALID_BODY) dai_body_destroy(state().world, piece.fixed);
    piece.fixed = DAI_INVALID_BODY;
}

float longest_half(const daidestruct::Piece &p) { return std::max({ p.half.x, p.half.y, p.half.z }); }

void shed(const Structure &s, uint32_t piece, int count, float speed) {
    const daidestruct::Piece &p = s.frame.piece(piece);
    Throw t;
    t.at = p.center;
    const float half = longest_half(p);
    t.spread = { half * 0.6f, half * 0.6f, half * 0.6f };
    dai_scene_color(state().scene, s.pieces[piece].entity, &t.color);
    t.count = count;
    t.size = half * BIT_OF_PIECE;
    t.out = speed;
    t.up = speed * 0.6f;
    throw_rubble(t);
}

void crack(const BreakPiece &piece, const daidestruct::Piece &shape, uint32_t number) {
    if (!piece.plain) return;
    const dai_mesh mesh = cracked_mesh(daidestruct::thin_axis(shape.half), number);
    if (mesh) dai_scene_set_render(state().scene, piece.entity, mesh, 0.95f, 0, 0);
}

}  // namespace

void raise_dust(const Structure &s, dai_vec3 at, float size, uint32_t count) {
    puff_dust(s.dust, at, size, count, state().run.destruction.clouds++);
}

void crumble(Structure &s, uint32_t piece) {
    DestructionRun &run = state().run.destruction;
    s.frame.remove(piece);
    drop_collider(s.pieces[piece]);
    dai_scene_set_visible(state().scene, s.pieces[piece].entity, 0);
    shed(s, piece, BITS_OF_A_CRUSHED, 5);
    if (run.crumbled++ % PIECES_PER_CLOUD == 0)
        raise_dust(s, s.frame.piece(piece).center, longest_half(s.frame.piece(piece)) * 2);
}

// It stays in the picture until its chunk gets a body. Its collider goes at once:
// chunks born inside standing ones would be thrown out like shells.
void release(Structure &s, FallingPieces falling) {
    for (uint32_t i : falling.pieces) {
        s.frame.remove(i);
        drop_collider(s.pieces[i]);
        falling.at.push_back(s.frame.piece(i));
        crack(s.pieces[i], s.frame.piece(i), i);
        shed(s, i, BITS_OF_A_LOOSE, 2.5f);
    }
    if (!falling.pieces.empty()) {
        const daidestruct::Piece &first = falling.at.front();
        raise_dust(s, first.center, longest_half(first) * 2);
    }
    state().run.destruction.waiting.push_back(std::move(falling));
}

}  // namespace daigame

// A piece leaving its structure: into rubble and dust, or into the queue of falling chunks.
#ifndef DAI_GAME_DESTRUCTION_DEBRIS_HPP
#define DAI_GAME_DESTRUCTION_DEBRIS_HPP

#include "breakable.hpp"

namespace daigame {

void crumble(Structure &s, uint32_t piece);
void release(Structure &s, FallingPieces falling);
// `count` clouds' worth of dust (0: the emitter's own burst) for a break of `size` metres.
void raise_dust(const Structure &s, dai_vec3 at, float size, uint32_t count = 0);

}  // namespace daigame

#endif

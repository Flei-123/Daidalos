// A piece leaving its structure: into dust, or into the queue of falling chunks.
#ifndef DAI_GAME_DESTRUCTION_DEBRIS_HPP
#define DAI_GAME_DESTRUCTION_DEBRIS_HPP

#include "breakable.hpp"

namespace daigame {

void crumble(Structure &s, uint32_t piece);
void release(Structure &s, FallingPieces falling);

}  // namespace daigame

#endif

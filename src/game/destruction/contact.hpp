// Do two turned boxes touch? Separating axis test with a margin.
#ifndef DAI_GAME_DESTRUCTION_CONTACT_HPP
#define DAI_GAME_DESTRUCTION_CONTACT_HPP

#include "support.hpp"

namespace daidestruct {

bool touching(const Piece &a, const Piece &b, float margin);
dai_vec3 world_reach(const Piece &p);
// At most `most` boxes that together cover the pieces.
std::vector<Piece> coarse_boxes(const std::vector<Piece> &pieces, size_t most);

}  // namespace daidestruct

#endif

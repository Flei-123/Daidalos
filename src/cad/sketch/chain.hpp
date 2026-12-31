// Segments given in any order and direction, joined into closed loops by position.
#ifndef DAI_CAD_CHAIN_HPP
#define DAI_CAD_CHAIN_HPP

#include "profile.hpp"

namespace daicad {

bool chain_loops(std::vector<Segment> segments, std::vector<Loop> &out, std::string *error);

}  // namespace daicad

#endif

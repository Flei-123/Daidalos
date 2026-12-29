// The words an agent describes a face with.
#ifndef DAI_AGENT_FACE_ORDER_HPP
#define DAI_AGENT_FACE_ORDER_HPP

#include "face/play.hpp"
#include "registry.hpp"

#include <string>

namespace daiagent {

// "happy", "tired=0.5", "jawOpen=0.6 eyeBlinkLeft=1": expressions and channels, mixed. A
// picture is a moment, so nothing blinks by itself in it.
Result face_order(const std::string &words, daiface::Order *out);

}  // namespace daiagent

#endif

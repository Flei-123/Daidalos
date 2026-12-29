// Caps and helmets that are not published but made here, from the head that wears them:
// a skin stretched over skull and ears above a line around forehead and nape, moved
// outward, with a rim.
#ifndef DAI_HUMAN_HEADWEAR_HPP
#define DAI_HUMAN_HEADWEAR_HPP

#include "body.hpp"
#include "garment.hpp"

namespace daihuman {

/* `cut` is "beanie" or "hard_hat". The result is like a published garment. */
bool make_headwear(const Body &body, const std::string &cut, Garment *out, std::string *err);

} // namespace daihuman

#endif

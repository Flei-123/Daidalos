// Whatever covers a head displaces the hair: what lies under it is pressed flat or left
// out, what comes out below its rim stays and leaves the rim in a soft curve.
#ifndef DAI_HUMAN_UNDER_HAT_HPP
#define DAI_HUMAN_UNDER_HAT_HPP

#include "sheet.hpp"

namespace daihuman {

/* `hair` may be a beard as well: a hood goes around the chin. */
void press_under(const Body &wearer, const Sheet &hat, Sheet *hair);

} // namespace daihuman

#endif

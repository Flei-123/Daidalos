// Clothes over clothes. Every garment was modelled over the bare body, so two of them
// cross. Seen from the bone, the outer one has to come later than the inner one.
#ifndef DAI_HUMAN_WEARING_HPP
#define DAI_HUMAN_WEARING_HPP

#include "sheet.hpp"

namespace daihuman {

/* Puts `inner` under `outer` and notes what is buried there. The softer one gives way: a
 * trouser leg goes into a boot, but over a shoe it falls. Where they overlap it then
 * hangs on the same bones as the other, so no pose drives one through the other. */
void wear_over(const Body &wearer, Sheet *outer, Sheet *inner);

} // namespace daihuman

#endif

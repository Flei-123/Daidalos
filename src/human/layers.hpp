// Clothes over clothes: what lies further in stays under what lies further out.
#ifndef DAI_HUMAN_LAYERS_HPP
#define DAI_HUMAN_LAYERS_HPP

#include "sheet.hpp"

namespace daihuman {

/* Every garment was modelled over the bare body, so two of them cross. Moves the points
 * of `inner` that stick out of `outer` to just below it, and notes what is buried.
 * `skin` are the normals of the body: a turned-in hem has none that says what is outside. */
void tuck(const Sheet &outer, const std::vector<V3> &skin, Sheet *inner);

/* The same for the body under its clothes, which were made for it: only a bulge sticks
 * out near an opening, and a throat in a wide collar is no bulge. */
void press_in(const Sheet &outer, const Body &wearer, const std::vector<V3> &skin, Sheet *body);

/* Leaves out what is buried, but for a seam along the edge of what lies over it: a
 * bent hip would push it through again. */
void drop_buried(Sheet *sheet);

} // namespace daihuman

#endif

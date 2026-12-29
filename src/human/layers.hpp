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

/* What is covered, less a margin along the edge: what lies below goes on under a wide
 * cuff for as far as one can look in, and a bent hip does not push it through. */
std::vector<bool> well_covered(const std::vector<bool> &covered, const std::vector<V3> &points, double margin);

/* Metres. One looks deep into a cuff at other clothes; skin fits its clothes, and what is
 * left of it below comes through when the limb bends. */
const double CLOTH_MARGIN = 0.08, SKIN_MARGIN = 0.02;

/* Leaves out what is buried and well covered. */
void drop_buried(Sheet *sheet, double margin);

/* Leaves out the shreds that cutting `whole` has set loose: the last corner of a hem in a
 * boot. A button was a piece of its own before and stays. */
void drop_shreds(const Sheet &whole, Sheet *cut);

} // namespace daihuman

#endif

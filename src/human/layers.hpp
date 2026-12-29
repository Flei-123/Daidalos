// Skin under clothes, and what of all layers nobody can see.
#ifndef DAI_HUMAN_LAYERS_HPP
#define DAI_HUMAN_LAYERS_HPP

#include "sheet.hpp"

namespace daihuman {

/* The body under its clothes, which were made for it: only a bulge sticks out near an
 * opening, and a throat in a wide collar is no bulge. Moves those points to just below
 * `outer` and notes what is buried. `skin` are the normals of the body: a turned-in hem
 * has none that says what is outside. */
void press_in(const Sheet &outer, const Body &wearer, const std::vector<V3> &skin, Sheet *body);

/* What is covered, less a margin along the edge: what lies below goes on under a wide
 * cuff for as far as one can look in, and a bent hip does not push it through. */
std::vector<bool> well_covered(const std::vector<bool> &covered, const std::vector<V3> &points, double margin);

/* Metres. One looks deep into a cuff at other clothes; skin fits its clothes, and what is
 * left of it below comes through when the limb bends. */
const double CLOTH_MARGIN = 0.08, SKIN_MARGIN = 0.02;

/* Leaves out what is buried deeper than one can look in. */
void drop_buried(Sheet *sheet);

/* Leaves out the shreds that cutting `whole` has set loose: the last corner of a hem in a
 * boot. A button was a piece of its own before and stays. */
void drop_shreds(const Sheet &whole, Sheet *cut);

/* For hair whose picture has no holes: its loose threads would be hard lines beside the
 * face. They lie on the hair itself, so nothing is missing without them. */
void drop_threads(Sheet *hair);

} // namespace daihuman

#endif

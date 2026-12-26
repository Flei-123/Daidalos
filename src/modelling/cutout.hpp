// A material whose picture is taken of modelled parts: a twig with all its
// needles becomes one texture with holes, which `card` elements carry.
#ifndef DAI_MODELLING_CUTOUT_HPP
#define DAI_MODELLING_CUTOUT_HPP

#include "asset.hpp"

namespace daimodel {

/* Alpha below this is a hole. */
const double kCutoff = 0.5;

/* Seen from above: x -0.5..0.5 goes across a picture, z 0..1 up it, from the
 * base of the twig to its tip. Several pictures share the texture (picture_cell),
 * and one may show cards that carry an earlier one: a bough made of its twigs. */
bool photograph(const Recipe &recipe, const Material &cutout, Maps &out, std::string *err);

} // namespace daimodel

#endif

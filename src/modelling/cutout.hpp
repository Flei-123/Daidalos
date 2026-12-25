// A material whose picture is taken of modelled parts: a twig with all its
// needles becomes one texture with holes, which `card` elements carry.
#ifndef DAI_MODELLING_CUTOUT_HPP
#define DAI_MODELLING_CUTOUT_HPP

#include "asset.hpp"

namespace daimodel {

/* Alpha below this is a hole. Under one half, or thin needles are lost. */
const double kCutoff = 0.4;

/* Seen from above: x -0.5..0.5 goes across the picture, z 0..1 up it, from the
 * base of the twig to its tip. */
bool photograph(const Recipe &recipe, const Material &cutout, Maps &out, std::string *err);

} // namespace daimodel

#endif

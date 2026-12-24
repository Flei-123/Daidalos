// Takes the grain out of gathered light without washing out its edges.
#ifndef DAI_LIGHT_SMOOTHING_HPP
#define DAI_LIGHT_SMOOTHING_HPP

#include "tracer.hpp"

namespace dailight {

/* Gives texels inside walls (`buried`) the light of their nearest good
 * neighbours, so no dark seam runs along the foot of a wall. */
void fill_buried(const LightPoints &points, const std::vector<uint8_t> &buried, std::vector<Arriving> *light);

/* A blur over texels of the same surface that already look alike. Every pass
 * reaches twice as far as the one before. */
void smooth(const LightPoints &points, int passes, std::vector<Arriving> *light);

} // namespace dailight

#endif

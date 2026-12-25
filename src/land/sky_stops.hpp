// The colours of a painted sky as a scene writes them: "0:1,0.13,0.04;0.2:0.5,0.4,0.6",
// the sine of the height above the horizon and the radiance there.
#ifndef DAI_LAND_SKY_STOPS_HPP
#define DAI_LAND_SKY_STOPS_HPP

#include "dai_sky.h"

#include <string>

namespace dailand {

// Fills up to DAI_SKY_STOPS and their count; an empty text gives none. false:
// `error` names what was not understood.
bool read_sky_stops(const char *text, dai_sky_stop out[DAI_SKY_STOPS], uint32_t *count, std::string *error);

}  // namespace dailand

#endif

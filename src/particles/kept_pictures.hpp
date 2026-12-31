// The pictures of smoke and flames, computed once per computer: from the second start on
// they come out of the texture cache (src/gputex/cache.hpp). Any thread.
#ifndef DAI_PARTICLES_KEPT_PICTURES_HPP
#define DAI_PARTICLES_KEPT_PICTURES_HPP

#include "pictures.hpp"

namespace daiparticles {

PuffPictures kept_puff_pictures();
Picture kept_flame_pictures();

}  // namespace daiparticles

#endif

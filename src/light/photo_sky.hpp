// A photographed sky (Radiance .hdr, src/dai_hdr.hpp) as the scene uses it: the
// picture for the renderer, a small copy for the baker, and what it says about
// sun and ambient light.
#ifndef DAI_PHOTO_SKY_HPP
#define DAI_PHOTO_SKY_HPP

#include "dai_hdr.hpp"

namespace dailight {

/* Radiance by direction, a few degrees per texel and without the sun, which is
 * a light of its own. */
struct SkyDome {
    uint32_t w = 0, h = 0;
    std::vector<float> rgb;         /* laid out like the picture */
    float brightness = 1;
    float turn = 0;                 /* degrees around +Y, against the clock seen from above */

    void radiance(const dai_vec3 &dir, float out[3]) const;
};

struct PhotoSky {
    uint32_t w = 0, h = 0;
    std::vector<uint32_t> texels;   /* RGB9E5 */
    daiimg::SkyLight light;
    float brightest = 0;            /* the sky without its sun stays below this, 0 = it has none */
    SkyDome dome;
};

bool read_photo_sky(const uint8_t *file, size_t size, PhotoSky *out, std::string *error);
/* `v` turned like the picture. */
dai_vec3 turned_sky(const dai_vec3 &v, float degrees);

} // namespace dailight

#endif

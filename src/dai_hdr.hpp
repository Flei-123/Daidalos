// Radiance .hdr pictures, and what a photographed sky says about its light.
#ifndef DAI_HDR_HPP
#define DAI_HDR_HPP

#include "daidalos.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace daiimg {

struct HdrPicture {
    uint32_t w = 0, h = 0;
    std::vector<float> rgb;        /* linear light, row 0 on top */
};

bool read_hdr(const uint8_t *file, size_t size, HdrPicture *out, std::string *why);

/* Where a point of a sky picture (longitude/latitude, u and v in 0..1) lies in
 * the world: the middle of the picture faces -Z, its right half +X, its top +Y.
 * Everything that draws or measures a sky uses this one. */
dai_vec3 sky_direction(float u, float v);

struct SkyLight {
    bool     has_sun = false;      /* one small source that casts shadows */
    dai_vec3 sun_direction{};      /* towards the sun */
    dai_vec3 sun_color{};          /* light on a surface facing it, linear */
    dai_vec3 sky_color{};          /* mean light from above, without the sun */
    dai_vec3 ground_color{};       /* mean light from below */
};
SkyLight measure_sky(const HdrPicture &sky);

} // namespace daiimg

#endif

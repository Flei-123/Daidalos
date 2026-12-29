// What a glTF animation says about itself beyond its keys.
#ifndef DAI_MOTION_CLIP_EXTRAS_HPP
#define DAI_MOTION_CLIP_EXTRAS_HPP

#include <cstdio>
#include <string>

namespace daimotion {

/* `speed` is the velocity (x, z) in m/s the figure has to travel with so the
 * planted feet of an on-the-spot loop stand still. */
inline std::string clip_extras(bool loop, double speed_x, double speed_z) {
    char text[96];
    std::snprintf(text, sizeof(text), "{\"loop\":%s,\"speed\":[%.4f,%.4f]}", loop ? "true" : "false", speed_x,
                  speed_z);
    return text;
}

} // namespace daimotion

#endif

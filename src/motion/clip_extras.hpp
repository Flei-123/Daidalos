// What a glTF animation says about itself beyond its keys.
#ifndef DAI_MOTION_CLIP_EXTRAS_HPP
#define DAI_MOTION_CLIP_EXTRAS_HPP

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace daimotion {

/* `speed` is the velocity (x, z) in m/s the figure has to travel with so the
 * planted feet of an on-the-spot loop stand still. `contacts` has one digit per
 * frame, evenly over the clip: bit 1 left foot down, bit 2 right foot down. */
inline std::string clip_extras(bool loop, double speed_x, double speed_z, const std::vector<uint8_t> &contacts) {
    char text[96];
    std::snprintf(text, sizeof(text), "{\"loop\":%s,\"speed\":[%.4f,%.4f],\"contacts\":\"", loop ? "true" : "false",
                  speed_x, speed_z);
    std::string out = text;
    for (uint8_t bits : contacts) out += static_cast<char>('0' + (bits & 3));
    return out + "\"}";
}

} // namespace daimotion

#endif

// What a moment of sound is like, every 10 ms: the spectrum's shape in bands.
#ifndef DAI_MOTION_LIPS_FEATURES_HPP
#define DAI_MOTION_LIPS_FEATURES_HPP

#include "lips.hpp"

namespace daimotion {
namespace lips {

const int    kBands = 20;
const double kHop = 0.010, kWindow = 0.025;   /* seconds */

struct Frame {
    std::array<float, kBands> band;   /* log energy per mel band */
    float loudness = 0;               /* 0..1 of the loudest frame */
    float hiss = 0;                   /* share of the energy above 3 kHz */
};

std::vector<Frame> features(const Sound &sound);

} // namespace lips
} // namespace daimotion

#endif

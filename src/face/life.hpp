// What a living person does without being told: blinks, breathes, never holds quite
// still. A function of a seed and the time alone, so a film renders any frame first.
#ifndef DAI_FACE_LIFE_HPP
#define DAI_FACE_LIFE_HPP

#include <cstdint>

namespace daiface {

struct Life {
    float blink = 0;                    // 0 open .. 1 closed
    float eye_yaw = 0, eye_pitch = 0;   // degrees the eyes have wandered
    float breath = 0;                   // 0 out .. 1 in
    float head_yaw = 0, head_pitch = 0, head_roll = 0;     // degrees
};

Life life_at(uint32_t seed, double seconds);

}  // namespace daiface

#endif

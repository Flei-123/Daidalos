// What is remembered of a shot to compare it with its neighbours.
#ifndef DAI_FILM_DIRECTION_SHOT_RECORD_HPP
#define DAI_FILM_DIRECTION_SHOT_RECORD_HPP

#include "daidalos.h"

#include <string>

namespace daifilm {
namespace direction {

struct ShotRecord {
    bool seen = false, composed = false;
    float first_luma = 0, last_luma = 0;
    std::string subject;
    float bearing = 0;              // degrees from the subject to the camera
    float share = 0;                // part of the picture's height the subject takes
    std::string line;               // "A|B" of a shot between two
    float line_side = 0;            // which side of it the camera is on
    double time = 0;                // of the last picture, for the speed of the camera
    dai_vec3 forward{};
};

}  // namespace direction
}  // namespace daifilm

#endif

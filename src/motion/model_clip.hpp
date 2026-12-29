// A library motion as a clip of a model recipe:
//   { "name": "walk", "motion": "walk_tired", "mirror": true, "from": 0, "to": 2 }
#ifndef DAI_MOTION_MODEL_CLIP_HPP
#define DAI_MOTION_MODEL_CLIP_HPP

#include "../modelling/clips.hpp"
#include "../modelling/json_read.hpp"

namespace daimotion {

/* `floor` is the height of the ground in the recipe's own metres. */
bool model_clip(const daimodel::Json &spec, const daimodel::Skeleton &skeleton, double floor, daimodel::Clip &out,
                std::string *err);

} // namespace daimotion

#endif

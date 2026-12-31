// A clip track that moves a whole chain by a curve instead of joint by joint:
// { "spline": "arm", "cycle" | "keys": [[at, [x,y,z], [x,y,z], ...], ...] }.
#ifndef DAI_MODELLING_SPLINE_CLIP_HPP
#define DAI_MODELLING_SPLINE_CLIP_HPP

#include "clips.hpp"

namespace daimodel {

/* Control points are in model metres with the rest of the figure at rest; the
 * chain's parent carries them along. The curve starts at the chain's first joint. */
bool add_spline_tracks(const Json &spec, const Skeleton &skeleton, Clip &clip, std::string *err);

} // namespace daimodel

#endif

// The colour a living face has and a photographed, evened-out skin has lost:
// blood at nose, cheeks, ears and chin, shade around the eyes.
#ifndef DAI_HUMAN_COMPLEXION_HPP
#define DAI_HUMAN_COMPLEXION_HPP

#include "painting.hpp"

#include "../modelling/skeleton.hpp"

namespace daihuman {

void flush_face(const ObjMesh &body, const daimodel::Skeleton &skeleton, Bitmap *skin);

} // namespace daihuman

#endif

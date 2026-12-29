// The edge of a beard. Published ones end like a cut mat; here every strand ends where
// it likes.
#ifndef DAI_HUMAN_FRINGE_HPP
#define DAI_HUMAN_FRINGE_HPP

#include "painting.hpp"

namespace daihuman {

/* Thins the picture out along the open edges of the mesh, `width` metres deep.
 * Strands run along v, as in all published hair. */
void fray(const ObjMesh &mesh, double width, Bitmap *hair);

} // namespace daihuman

#endif

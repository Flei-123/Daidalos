// Inner sides: the renderer draws front faces only.
#ifndef DAI_HUMAN_BACKS_HPP
#define DAI_HUMAN_BACKS_HPP

#include "../modelling/mesh.hpp"

namespace daihuman {

enum class Backs {
    HEMS,          /* where one can look in: around the collar, the sleeves, the hem */
    ALL,
    STRANDS,       /* all, and lit alike from both sides */
};

void add_backs(Backs backs, daimodel::TriMesh *m);

} // namespace daihuman

#endif

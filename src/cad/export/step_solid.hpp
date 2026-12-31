// The exact boundary of a part as STEP entities.
#ifndef DAI_CAD_STEP_SOLID_HPP
#define DAI_CAD_STEP_SOLID_HPP

#include "../brep/brep.hpp"
#include "step_text.hpp"

namespace daicad {

/* The entity of every solid, hollows included. */
std::vector<int> write_step_solids(StepText &out, const Brep &brep, const std::string &name);

}  // namespace daicad

#endif

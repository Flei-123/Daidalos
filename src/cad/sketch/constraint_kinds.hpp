// What a constraint can say. Each kind appends its residuals; adding one is one row
// of the table in constraint_kinds.cpp.
#ifndef DAI_CAD_CONSTRAINT_KINDS_HPP
#define DAI_CAD_CONSTRAINT_KINDS_HPP

#include "constrained.hpp"
#include "solver.hpp"

namespace daicad {

struct Constraint {
    std::string kind;
    std::vector<std::string> refs;
    double value = 0, value2 = 0;       /* dimension, or the pinned position of "fix" */
};

/* False when the kind is unknown or a reference does not fit it. The equations
 * capture the sketch, which has to outlive them. */
bool equations(const Constrained &sketch, const Constraint &constraint, Residuals &out, std::string *error);

/* Arguments a kind takes: references, and whether a number follows. */
bool signature(const std::string &kind, int *refs, bool *has_value);

}  // namespace daicad

#endif

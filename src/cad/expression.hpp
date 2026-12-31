// Numbers of a recipe may be formulas over its parameters: "width / 2 - 4".
#ifndef DAI_CAD_EXPRESSION_HPP
#define DAI_CAD_EXPRESSION_HPP

#include <functional>
#include <string>

namespace daicad {

/* Looks a name up; false if there is no such parameter. */
using Lookup = std::function<bool(const std::string &name, double *value, std::string *error)>;

/* + - * / ^, brackets, pi, sin cos tan asin acos atan atan2 sqrt abs floor ceil round
 * min max. Angles of the functions are degrees, like everywhere in a recipe. */
bool evaluate(const std::string &text, const Lookup &lookup, double *out, std::string *error);

}  // namespace daicad

#endif

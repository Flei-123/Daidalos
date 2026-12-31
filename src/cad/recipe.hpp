// Reading a part recipe: every number may be a formula, every complaint names the
// place it comes from. The first error wins and later reads return defaults.
#ifndef DAI_CAD_RECIPE_HPP
#define DAI_CAD_RECIPE_HPP

#include "dai_json.hpp"
#include "geometry.hpp"

#include <map>
#include <set>
#include <string>

namespace daicad {

using Value = daijson::Value;

class Recipe {
public:
    /* `overrides` replace the recipe's own parameter values. */
    Recipe(const Value *params, const std::map<std::string, double> &overrides);

    bool ok() const { return error_.empty(); }
    const std::string &error() const { return error_; }
    /* Returns false so a reader can `return recipe.fail(...)`. */
    bool fail(const std::string &where, const std::string &what);

    double number(const Value *v, const std::string &where);
    /* The member `key` of `object`, or `fallback` when there is none. */
    double number(const Value *object, const char *key, double fallback, const std::string &where);
    double required(const Value *object, const char *key, const std::string &where);
    bool point2(const Value *v, double out[2], const std::string &where);
    V3 point3(const Value *object, const char *key, V3 fallback, const std::string &where);

    /* Parameters as they resolved, and overrides no parameter has. */
    const std::map<std::string, double> &values() const { return values_; }
    bool resolve_all();

private:
    bool parameter(const std::string &name, double *out, std::string *error);

    const Value *params_;
    std::map<std::string, double> values_;
    std::map<std::string, double> overrides_;
    std::set<std::string> resolving_;
    std::string error_;
};

}  // namespace daicad

#endif

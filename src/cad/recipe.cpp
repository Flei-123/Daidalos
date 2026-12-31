#include "recipe.hpp"

#include "expression.hpp"

namespace daicad {

Recipe::Recipe(const Value *params, const std::map<std::string, double> &overrides)
    : params_(params), overrides_(overrides) {}

bool Recipe::fail(const std::string &where, const std::string &what) {
    if (error_.empty()) error_ = where + ": " + what;
    return false;
}

bool Recipe::parameter(const std::string &name, double *out, std::string *error) {
    const auto known = values_.find(name);
    if (known != values_.end()) { *out = known->second; return true; }
    const auto forced = overrides_.find(name);
    const Value *v = params_ ? params_->get(name.c_str()) : nullptr;
    if (!v) { *error = "unknown parameter '" + name + "'"; return false; }
    if (forced != overrides_.end()) {
        *out = forced->second;
    } else if (v->type == Value::NUMBER) {
        *out = v->number;
    } else if (v->type == Value::STRING) {
        if (!resolving_.insert(name).second) { *error = "parameter '" + name + "' depends on itself"; return false; }
        const Lookup lookup = [this](const std::string &n, double *o, std::string *e) { return parameter(n, o, e); };
        const bool good = evaluate(v->str, lookup, out, error);
        resolving_.erase(name);
        if (!good) return false;
    } else {
        *error = "parameter '" + name + "' is not a number or a formula";
        return false;
    }
    values_[name] = *out;
    return true;
}

bool Recipe::resolve_all() {
    for (const auto &forced : overrides_)
        if (!params_ || !params_->get(forced.first.c_str())) return fail("set", "no parameter '" + forced.first + "'");
    if (!params_) return true;
    for (const daijson::Member &m : params_->members) {
        double value = 0;
        std::string why;
        if (!parameter(m.key, &value, &why)) return fail("params." + m.key, why);
    }
    return true;
}

double Recipe::number(const Value *v, const std::string &where) {
    if (v && v->type == Value::NUMBER) return v->number;
    if (!v || v->type != Value::STRING) { fail(where, "a number or a formula is expected"); return 0; }
    double out = 0;
    std::string why;
    const Lookup lookup = [this](const std::string &n, double *o, std::string *e) { return parameter(n, o, e); };
    if (!evaluate(v->str, lookup, &out, &why)) fail(where, why + " in \"" + v->str + "\"");
    return out;
}

double Recipe::number(const Value *object, const char *key, double fallback, const std::string &where) {
    const Value *v = object ? object->get(key) : nullptr;
    return v ? number(v, where + "." + key) : fallback;
}

double Recipe::required(const Value *object, const char *key, const std::string &where) {
    const Value *v = object ? object->get(key) : nullptr;
    if (!v) { fail(where, std::string("\"") + key + "\" is missing"); return 0; }
    return number(v, where + "." + key);
}

bool Recipe::point2(const Value *v, double out[2], const std::string &where) {
    if (!v || v->size() != 2) return fail(where, "[x, y] is expected");
    out[0] = number(v->at(0), where);
    out[1] = number(v->at(1), where);
    return ok();
}

V3 Recipe::point3(const Value *object, const char *key, V3 fallback, const std::string &where) {
    const Value *v = object ? object->get(key) : nullptr;
    if (!v) return fallback;
    const std::string at = where + "." + key;
    if (v->size() != 3) { fail(at, "[x, y, z] is expected"); return fallback; }
    return v3(number(v->at(0), at), number(v->at(1), at), number(v->at(2), at));
}

}  // namespace daicad

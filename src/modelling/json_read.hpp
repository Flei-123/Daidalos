// Reading recipe values with defaults. A missing key is the default; a key of
// the wrong shape is reported by the caller through require_*.
#ifndef DAI_MODELLING_JSON_READ_HPP
#define DAI_MODELLING_JSON_READ_HPP

#include "dai_json.hpp"
#include "mesh.hpp"

#include <cstring>
#include <string>

namespace daimodel {

using Json = daijson::Value;

inline double number(const Json &o, const char *key, double fallback) { return o.num_at(key, fallback); }
inline int integer(const Json &o, const char *key, int fallback) { return o.int_at(key, fallback); }
inline std::string text(const Json &o, const char *key, const char *fallback = "") {
    return o.str_at(key, fallback);
}
inline bool flag(const Json &o, const char *key, bool fallback) {
    const Json *v = o.get(key);
    return v && v->type == Json::BOOL ? v->boolean : fallback;
}

/* [x,y,z], or one number for all three axes. */
inline V3 vector3(const Json *v, V3 fallback) {
    if (!v) return fallback;
    if (v->type == Json::NUMBER) return v3(v->number, v->number, v->number);
    if (v->type != Json::ARRAY || v->size() != 3) return fallback;
    return v3(v->at(0)->num(), v->at(1)->num(), v->at(2)->num());
}
inline V3 vector3(const Json &o, const char *key, V3 fallback) { return vector3(o.get(key), fallback); }

/* [start,end] ramp, or one number for both ends. */
inline void range(const Json &o, const char *key, double *lo, double *hi) {
    const Json *v = o.get(key);
    if (!v) return;
    if (v->type == Json::NUMBER) { *lo = *hi = v->number; return; }
    if (v->size() == 2) { *lo = v->at(0)->num(); *hi = v->at(1)->num(); }
}

inline bool fail(std::string *err, const std::string &what) {
    if (err) *err = what;
    return false;
}

} // namespace daimodel

#endif

// What the sources share: asking for JSON, and trusting none of it.
#ifndef DAI_ASSETLIB_ANSWER_HPP
#define DAI_ASSETLIB_ANSWER_HPP

#include "source.hpp"

#include "../dai_json.hpp"

namespace daiasset {

inline bool fail(std::string *why, const std::string &what) {
    *why = what;
    return false;
}

inline bool fetch_json(const Fetch &fetch, const std::string &url, daijson::Document *doc, std::string *why) {
    Bytes body;
    std::string error;
    if (!fetch(url, &body, why)) return false;
    if (doc->parse((const char *)body.data(), body.size(), &error) && doc->root()->type == daijson::Value::OBJECT) return true;
    return fail(why, url + " gave no readable answer: " + error);
}

/* The answer names the file to load. It may only point back at the source. */
inline bool fetch_file(const Fetch &fetch, const std::string &url, const std::string &home, Bytes *body, std::string *why) {
    if (url.compare(0, home.size(), home) != 0) return fail(why, "the source points elsewhere: " + url);
    return fetch(url, body, why);
}

/* A walk down objects by key; null as soon as one is missing. */
inline const daijson::Value *descend(const daijson::Value *v, std::initializer_list<const char *> keys) {
    for (const char *key : keys) v = v ? v->get(key) : nullptr;
    return v;
}

} // namespace daiasset

#endif

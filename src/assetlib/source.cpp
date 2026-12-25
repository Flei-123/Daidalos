#include "source.hpp"

#include "../dai_http.hpp"

namespace daiasset {

namespace {

const size_t MAX_ID = 80;
const size_t MAX_DOWNLOAD = (size_t)512 << 20;
const unsigned TIMEOUT_MS = 300000;

const struct { Kind kind; const char *name; } KINDS[] = { { Kind::SURFACE, "surface" }, { Kind::SKY, "sky" },
                                                            { Kind::MODEL, "model" } };

} // namespace

Fetch net_fetch() {
    return [](const std::string &url, Bytes *body, std::string *why) {
        daihttp::Limits limits;
        limits.timeout_ms = TIMEOUT_MS;
        limits.max_bytes = MAX_DOWNLOAD;
        std::string reason;
        if (daihttp::get(url, limits, body, &reason)) return true;
        *why = "cannot fetch " + url + ": " + reason;
        return false;
    };
}

const char *kind_name(Kind kind) {
    for (const auto &k : KINDS) if (k.kind == kind) return k.name;
    return "";
}

bool kind_from(const std::string &name, Kind *kind) {
    for (const auto &k : KINDS)
        if (name == k.name) { *kind = k.kind; return true; }
    return false;
}

bool offers(const Source &source, Kind kind) {
    return kind == Kind::SURFACE || (kind == Kind::SKY ? source.skies : source.models);
}

const std::vector<Source> &sources() {
    static const std::vector<Source> all = { POLY_HAVEN, AMBIENT_CG };
    return all;
}

const Source *find_source(const std::string &name) {
    for (const Source &s : sources()) if (name == s.name) return &s;
    return nullptr;
}

bool id_is_valid(const std::string &id) {
    if (id.empty() || id.size() > MAX_ID) return false;
    for (const char c : id) {
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (!letter && !(c >= '0' && c <= '9') && c != '-' && c != '_') return false;
    }
    return true;
}

} // namespace daiasset

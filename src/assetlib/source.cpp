#include "source.hpp"

#include "../dai_cache_dir.hpp"
#include "../dai_file.hpp"
#include "../dai_http.hpp"

#include <cctype>
#include <filesystem>

namespace daiasset {

namespace {

const size_t MAX_ID = 80;
const size_t MAX_DOWNLOAD = (size_t)512 << 20;
const unsigned TIMEOUT_MS = 300000;

const struct { Kind kind; const char *name; } KINDS[] = { { Kind::SURFACE, "surface" }, { Kind::SKY, "sky" },
                                                            { Kind::MODEL, "model" }, { Kind::SOUND, "sound" } };

const size_t COMMIT_LENGTH = 40;

/* A link pinned to a commit can never change what it gives. */
bool is_pinned(const std::string &url) {
    const std::string marker = "/resolve/";
    const size_t at = url.find(marker);
    if (at == std::string::npos) return false;
    const size_t commit = at + marker.size(), end = url.find('/', commit);
    return end - commit == COMMIT_LENGTH && url.find_first_not_of("0123456789abcdef", commit) == end;
}

std::string cache_file(const std::string &url) {
    const std::string dir = daicache::user_dir("library");
    if (dir.empty() || !is_pinned(url)) return "";
    std::string name = url.substr(url.find("/resolve/") + 9);
    for (char &c : name)
        if (!std::isalnum((unsigned char)c) && c != '.' && c != '-') c = '_';
    return dir + "/" + name;
}

/* Renamed into place, so that a second process never reads half a file. */
void keep(const std::string &file, const Bytes &body) {
    std::error_code failed;
    std::filesystem::create_directories(std::filesystem::u8path(file).parent_path(), failed);
    const std::string part = file + ".part";
    if (daifile::write(part.c_str(), body.data(), body.size()))
        std::filesystem::rename(std::filesystem::u8path(part), std::filesystem::u8path(file), failed);
}

} // namespace

Fetch net_fetch() {
    return [](const std::string &url, Bytes *body, std::string *why) {
        const std::string cached = cache_file(url);
        if (!cached.empty() && daifile::read(cached.c_str(), body)) return true;
        daihttp::Limits limits;
        limits.timeout_ms = TIMEOUT_MS;
        limits.max_bytes = MAX_DOWNLOAD;
        std::string reason;
        if (!daihttp::get(url, limits, body, &reason)) {
            *why = "cannot fetch " + url + ": " + reason;
            return false;
        }
        if (!cached.empty()) keep(cached, *body);
        return true;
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
    return (source.kinds & offer(kind)) != 0;
}

const std::vector<Source> &sources() {
    static const std::vector<Source> all = { POLY_HAVEN, AMBIENT_CG, FSD50K };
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

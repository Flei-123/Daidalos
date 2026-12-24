// Poly Haven: one JSON per asset with a link to every map in every size.
//
// Its API asks two things: a User-Agent with the program's name (dai_http.cpp)
// and that users see where the assets come from (the answers name the source).
#include "answer.hpp"

#include <algorithm>
#include <cctype>

namespace daiasset {

namespace {

const std::string API = "https://api.polyhaven.com/", FILES = "https://dl.polyhaven.org/";
const int SKY_TYPE = 0, SURFACE_TYPE = 1;

struct Wanted { const char *key; Role role; };
/* "arm" is already packed the way the engine wants it. */
const Wanted ALWAYS[] = { { "Diffuse", Role::COLOR }, { "nor_gl", Role::NORMAL }, { "Displacement", Role::HEIGHT } };
const Wanted PACKED = { "arm", Role::ORM };
const Wanted SINGLE[] = { { "AO", Role::OCCLUSION }, { "Rough", Role::ROUGHNESS }, { "Metal", Role::METALLIC } };

std::string size_name(int resolution_k) { return std::to_string(resolution_k) + "k"; }

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return text;
}

bool describe(const Request &request, const Fetch &fetch, Asset *asset, std::string *why) {
    daijson::Document info;
    if (!fetch_json(fetch, API + "info/" + request.id, &info, why)) return false;
    const daijson::Value *root = info.root();
    const int type = root->int_at("type", -1);
    if (type != SKY_TYPE && type != SURFACE_TYPE) return fail(why, request.id + " is neither a surface nor a sky");
    asset->id = request.id;
    asset->name = root->str_at("name", request.id.c_str());
    asset->kind = type == SKY_TYPE ? Kind::SKY : Kind::SURFACE;
    asset->page = "https://polyhaven.com/a/" + request.id;
    if (const daijson::Value *authors = root->get("authors"))
        for (const daijson::Member &m : authors->members) asset->authors += (asset->authors.empty() ? "" : ", ") + m.key;
    const daijson::Value *size = root->get("dimensions");       /* millimetres */
    if (size && size->size() >= 2) {
        asset->width_m = size->at(0)->num() / 1000;
        asset->height_m = size->at(1)->num() / 1000;
    }
    return true;
}

/* True without a file when the asset has no such map. */
bool add_map(const daijson::Value *entry, Role role, const Fetch &fetch, Asset *asset, std::string *why) {
    if (!entry) return true;
    Map map;
    map.role = role;
    if (!fetch_file(fetch, entry->str_at("url"), FILES, &map.file, why)) return false;
    if (map.file.size() != (size_t)entry->num_at("size", 0)) return fail(why, "a map arrived incomplete");
    asset->maps.push_back(std::move(map));
    return true;
}

bool download_sky(const daijson::Value *files, const std::string &size, const Fetch &fetch, Asset *asset, std::string *why) {
    const daijson::Value *entry = descend(files, { "hdri", size.c_str(), "hdr" });
    if (!entry) return fail(why, asset->id + " has no .hdr in " + size);
    return add_map(entry, Role::SKY, fetch, asset, why);
}

bool download_surface(const daijson::Value *files, const std::string &size, const Fetch &fetch, Asset *asset,
                      std::string *why) {
    const auto entry = [&](const Wanted &w) { return descend(files, { w.key, size.c_str(), "jpg" }); };
    if (!entry(ALWAYS[0])) return fail(why, asset->id + " has no colour map in " + size);
    for (const Wanted &w : ALWAYS) if (!add_map(entry(w), w.role, fetch, asset, why)) return false;
    if (entry(PACKED)) return add_map(entry(PACKED), PACKED.role, fetch, asset, why);
    for (const Wanted &w : SINGLE) if (!add_map(entry(w), w.role, fetch, asset, why)) return false;
    return true;
}

bool download(const Request &request, const Fetch &fetch, Asset *asset, std::string *why) {
    daijson::Document files;
    if (!describe(request, fetch, asset, why) || !fetch_json(fetch, API + "files/" + request.id, &files, why)) return false;
    return (asset->kind == Kind::SKY ? download_sky : download_surface)(files.root(), size_name(request.resolution_k), fetch,
                                                                        asset, why);
}

/* An asset matches when its id, name, tags and categories hold every word. */
bool matches(const daijson::Member &asset, const std::string &words) {
    std::string about = asset.key + " " + asset.value->str_at("name");
    for (const char *list : { "tags", "categories" })
        if (const daijson::Value *v = asset.value->get(list))
            for (size_t i = 0; i < v->size(); ++i) about += std::string(" ") + v->at(i)->string();
    about = lower(about);
    const std::string wanted = lower(words) + " ";
    for (size_t at = 0, space; (space = wanted.find(' ', at)) != std::string::npos; at = space + 1)
        if (about.find(wanted.substr(at, space - at)) == std::string::npos) return false;
    return true;
}

bool search(Kind kind, const std::string &words, size_t limit, const Fetch &fetch, std::vector<Hit> *hits, std::string *why) {
    daijson::Document list;
    if (!fetch_json(fetch, API + "assets?type=" + (kind == Kind::SKY ? "hdris" : "textures"), &list, why)) return false;
    std::vector<const daijson::Member *> found;
    for (const daijson::Member &m : list.root()->members)
        if (id_is_valid(m.key) && matches(m, words)) found.push_back(&m);
    std::stable_sort(found.begin(), found.end(), [](const daijson::Member *a, const daijson::Member *b) {
        return a->value->num_at("download_count", 0) > b->value->num_at("download_count", 0);
    });
    if (found.size() > limit) found.resize(limit);
    for (const daijson::Member *m : found) hits->push_back({ m->key, m->value->str_at("name", m->key.c_str()) });
    return true;
}

} // namespace

const Source POLY_HAVEN = { "polyhaven", "Poly Haven", "https://polyhaven.com", "CC0-1.0", "https://polyhaven.com/license",
                            true, search, download };

} // namespace daiasset

// ambientCG: one zip per asset and size. Its skies are OpenEXR, which the
// engine does not read, so only surfaces are offered.
#include "answer.hpp"

#include "../dai_zip.hpp"

#include <cstdio>

namespace daiasset {

namespace {

const std::string HOME = "https://ambientcg.com/";
const std::string API = HOME + "api/v2/full_json?type=Material&include=downloadData,dimensionsData";

/* The end of a map's name inside the zip: Asphalt012_1K-JPG_Color.jpg */
const struct { const char *ending; Role role; } NAMES[] = {
    { "_Color.jpg", Role::COLOR },         { "_NormalGL.jpg", Role::NORMAL },
    { "_Roughness.jpg", Role::ROUGHNESS }, { "_AmbientOcclusion.jpg", Role::OCCLUSION },
    { "_Metalness.jpg", Role::METALLIC },  { "_Displacement.jpg", Role::HEIGHT },
};

bool ends_with(const std::string &text, const std::string &ending) {
    return text.size() >= ending.size() && text.compare(text.size() - ending.size(), ending.size(), ending) == 0;
}

/* The words go into a query, so everything but letters and digits is escaped. */
std::string escaped(const std::string &words) {
    std::string out;
    for (const unsigned char c : words) {
        char text[4];
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        std::snprintf(text, sizeof(text), plain ? "%c" : "%%%02X", c);
        out += text;
    }
    return out;
}

const daijson::Value *find_download(const daijson::Value *asset, const std::string &size) {
    const daijson::Value *list =
        descend(asset, { "downloadFolders", "default", "downloadFiletypeCategories", "zip", "downloads" });
    for (size_t i = 0; list && i < list->size(); ++i)
        if (size == list->at(i)->str_at("attribute")) return list->at(i);
    return nullptr;
}

bool unpack(const Bytes &zip, Asset *asset, std::string *why) {
    std::vector<daizip::Entry> entries;
    if (!daizip::read(zip.data(), zip.size(), &entries, why)) return false;
    for (const daizip::Entry &e : entries)
        for (const auto &known : NAMES) {
            if (!ends_with(e.name, known.ending)) continue;
            if (!e.data) return fail(why, e.name + " is compressed, only stored entries are read");
            asset->maps.push_back({ known.role, Bytes(e.data, e.data + e.size) });
        }
    return true;
}

bool download(const Request &request, const Fetch &fetch, Asset *asset, std::string *why) {
    daijson::Document answer;
    if (!fetch_json(fetch, API + "&id=" + request.id, &answer, why)) return false;
    const daijson::Value *found = answer.root()->get("foundAssets"), *about = found ? found->at(0) : nullptr;
    if (!about) return fail(why, "ambientCG has no surface " + request.id);
    const std::string size = std::to_string(request.resolution_k) + "K-JPG";
    const daijson::Value *file = find_download(about, size);
    if (!file) return fail(why, request.id + " is not offered as " + size);
    asset->id = request.id;
    asset->name = about->str_at("displayName", request.id.c_str());
    asset->authors = "ambientCG";
    asset->page = HOME + "a/" + request.id;
    asset->width_m = about->num_at("dimensionX", 0) / 100;       /* centimetres */
    asset->height_m = about->num_at("dimensionY", 0) / 100;
    Bytes zip;
    if (!fetch_file(fetch, file->str_at("downloadLink"), HOME, &zip, why)) return false;
    return unpack(zip, asset, why);
}

bool search(Kind, const std::string &words, size_t limit, const Fetch &fetch, std::vector<Hit> *hits, std::string *why) {
    daijson::Document answer;
    if (!fetch_json(fetch, API + "&limit=" + std::to_string(limit) + "&q=" + escaped(words), &answer, why)) return false;
    const daijson::Value *found = answer.root()->get("foundAssets");
    for (size_t i = 0; found && i < found->size(); ++i) {
        const std::string id = found->at(i)->str_at("assetId");
        if (id_is_valid(id)) hits->push_back({ id, found->at(i)->str_at("displayName", id.c_str()) });
    }
    return true;
}

} // namespace

const Source AMBIENT_CG = { "ambientcg", "ambientCG", "https://ambientcg.com", "CC0-1.0",
                            "https://docs.ambientcg.com/license/", offer(Kind::SURFACE), search, download };

} // namespace daiasset

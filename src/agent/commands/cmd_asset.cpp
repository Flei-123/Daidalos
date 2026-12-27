// asset.* - free surfaces, skies, models and sounds from the net, with their licences.
// See docs/ASSET_LIBRARY.md.
#include "../session.hpp"

#include "assetlib/install.hpp"

#include <algorithm>

namespace daiagent {
namespace {

using daiasset::Entry;
using daiasset::Source;

const int FEWEST_TRIANGLES = 100, MOST_TRIANGLES = 2000000;
const int DEFAULT_HITS = 20, MAX_HITS = 100;

const Param SOURCE = { "source", STRING, true, "name from asset.sources" };
const Param PROJECT = { "project", STRING, false, "project directory (default: DAI_PROJECT)" };

Result find_project(const Args &args, std::string *folder) {
    SceneRef ref;
    const Result found = resolve_scene(args, &ref);
    *folder = ref.project;
    return found;
}

Json light_json(const daiimg::SkyLight &light) {
    Json out = Json::object();
    if (light.has_sun)
        out.set("sun_direction", Json::vec3(light.sun_direction)).set("sun_color", Json::vec3(light.sun_color));
    return out.set("sky_color", Json::vec3(light.sky_color)).set("ground_color", Json::vec3(light.ground_color));
}

/* Every piece with its size, so that a caller sees the scale without a picture. */
Json models_json(const std::string &folder, const std::vector<daiasset::ModelReport> &models) {
    Json list = Json::array();
    for (const daiasset::ModelReport &m : models) {
        Json triangles = Json::array(), size = Json::array();
        for (const size_t count : m.triangles) triangles.push(count);
        for (const double edge : m.size_m) size.push(edge);
        list.push(Json::object().set("model", folder + m.file).set("size_m", size).set("triangles", triangles));
    }
    return list;
}

Json installed_json(const daiasset::Installed &done) {
    Json out = daiasset::entry_json(done.entry);
    const std::string folder = "assets/" + done.entry.folder() + "/";
    out.set("folder", folder);
    if (done.entry.kind == daiasset::Kind::SKY) out.set("light", light_json(done.light));
    else if (done.entry.kind == daiasset::Kind::MODEL) out.set("models", models_json(folder, done.models));
    else if (done.entry.kind == daiasset::Kind::SOUND) out.set("file", folder + done.entry.id + ".wav");
    else out.set("material", folder + done.entry.id + ".daimat");
    Json warnings = Json::array();
    for (const std::string &warning : done.warnings) warnings.push(warning);
    return out.set("warnings", warnings);
}

Result asset_sources(const Args &) {
    Json list = Json::array();
    for (const Source &s : daiasset::sources()) {
        Json kinds = Json::array();
        for (const daiasset::Kind kind : { daiasset::Kind::SURFACE, daiasset::Kind::SKY, daiasset::Kind::MODEL,
                                           daiasset::Kind::SOUND })
            if (daiasset::offers(s, kind)) kinds.push(daiasset::kind_name(kind));
        list.push(Json::object().set("name", s.name).set("title", s.title).set("home", s.home).set("kinds", kinds)
                      .set("licence", s.licence).set("licence_url", s.licence_url));
    }
    return Result::success(Json::object().set("sources", list));
}

Result asset_search(const Args &args) {
    const Source *source = daiasset::find_source(args.str("source"));
    if (!source) return Result::fail(code::NOT_FOUND, "no source '" + args.str("source") + "', see asset.sources");
    daiasset::Kind kind;
    const char *usual = daiasset::offers(*source, daiasset::Kind::SURFACE) ? "surface" : "sound";
    if (!daiasset::kind_from(args.str("kind", usual), &kind))
        return Result::fail(code::BAD_PARAM, "kind is surface, sky, model or sound");
    if (!daiasset::offers(*source, kind))
        return Result::fail(code::BAD_PARAM, std::string(source->title) + " has nothing of this kind the engine reads");
    const int limit = args.integer("limit", DEFAULT_HITS);
    if (limit < 1 || limit > MAX_HITS) return Result::fail(code::BAD_PARAM, "limit must be 1..100");
    std::vector<daiasset::Hit> hits;
    std::string why;
    if (!source->search(kind, args.str("words"), (size_t)limit, daiasset::net_fetch(), &hits, &why))
        return Result::fail(code::IO, why);
    Json list = Json::array();
    for (const daiasset::Hit &hit : hits) list.push(Json::object().set("id", hit.id).set("name", hit.name));
    return Result::success(Json::object().set("from", source->title).set("home", source->home).set("assets", list));
}

Result asset_import(const Args &args) {
    std::string project, why;
    const Result found = find_project(args, &project);
    if (!found.ok) return found;
    daiasset::Order order;
    order.source = args.str("source");
    order.id = args.str("id");
    order.resolution_k = args.integer("resolution", order.resolution_k);
    order.tile_m = args.num("tile_m", 0);
    order.relief_m = args.num("relief_m", 0);
    order.graph = args.flag("graph", false);
    const int triangles = args.integer("triangles", (int)order.triangles);
    if (triangles < FEWEST_TRIANGLES || triangles > MOST_TRIANGLES)
        return Result::fail(code::BAD_PARAM, "triangles is 100..2000000");
    order.triangles = (size_t)triangles;
    if (order.resolution_k != 1 && order.resolution_k != 2 && order.resolution_k != 4 && order.resolution_k != 8)
        return Result::fail(code::BAD_PARAM, "resolution is 1, 2, 4 or 8, thousands of pixels");
    daiasset::Installed done;
    if (!daiasset::install(project, order, daiasset::net_fetch(), &done, &why)) return Result::fail(code::IO, why);
    return Result::success(installed_json(done));
}

Result asset_restore(const Args &args) {
    std::string project, why;
    const Result found = find_project(args, &project);
    if (!found.ok) return found;
    daiasset::Licences licences(project);
    if (!licences.load(&why)) return Result::fail(code::IO, why);
    Json restored = Json::array();
    for (const Entry &entry : licences.entries()) {
        if (licences.missing(entry).empty()) continue;
        daiasset::Installed done;
        if (!daiasset::install(project, daiasset::order_of(entry), daiasset::net_fetch(), &done, &why))
            return Result::fail(code::IO, entry.id + ": " + why);
        restored.push(entry.source + "/" + entry.id);
    }
    return Result::success(Json::object().set("restored", restored).set("assets", licences.entries().size()));
}

Result asset_licences(const Args &args) {
    std::string project, why;
    const Result found = find_project(args, &project);
    if (!found.ok) return found;
    daiasset::Licences licences(project);
    if (!licences.load(&why)) return Result::fail(code::IO, why);
    Json list = Json::array(), missing = Json::array(), unlisted = Json::array();
    for (const Entry &entry : licences.entries()) {
        list.push(daiasset::entry_json(entry));
        for (const std::string &file : licences.missing(entry)) missing.push("assets/" + entry.folder() + "/" + file);
    }
    for (const std::string &folder : licences.unlisted()) unlisted.push("assets/" + folder);
    return Result::success(Json::object().set("assets", list).set("missing", missing).set("unlisted", unlisted));
}

void register_asset_commands() {
    add_command({ "asset.sources", "Libraries of free surfaces, skies and models, and the licence each one gives.", {}, asset_sources });
    add_command({ "asset.search", "Searches a library on the net: surfaces, skies, models or recorded sounds.",
                  { SOURCE, { "words", STRING, true, "what it shows, for example: worn asphalt" },
                    { "kind", STRING, false, "surface (default), sky, model or sound" },
                    { "limit", INTEGER, false, "answers, 1..100 (default 20)" } },
                  asset_search });
    add_command({ "asset.import", "Downloads a photographed surface as a material, a sky with the light it gives, a finished model as .glb with levels of detail, or a recorded sound as .wav, and lists its licence.",
                  { SOURCE, { "id", STRING, true, "asset id from asset.search" }, PROJECT,
                    { "resolution", INTEGER, false, "thousands of pixels: 1, 2 (default), 4 or 8" },
                    { "tile_m", NUMBER, false, "metres one repeat covers (default: what the source says)" },
                    { "relief_m", NUMBER, false, "metres between height 0 and 1 (default: measured from the normal map)" },
                    { "triangles", INTEGER, false, "of a model: at most this many per piece (default 40000)" },
                    { "graph", BOOLEAN, false, "also write a .daitex, for model recipes and other graphs" } },
                  asset_import, true });
    add_command({ "asset.restore", "Downloads what assets/library/licences.json lists and is not on disk.", { PROJECT },
                  asset_restore, true });
    add_command({ "asset.licences", "Every imported asset with author, licence and page; what is missing or has no licence.",
                  { PROJECT }, asset_licences });
}

DAI_COMMAND_MODULE(register_asset_commands)

}  // namespace
}  // namespace daiagent

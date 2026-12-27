#include "install.hpp"

#include "answer.hpp"
#include "surface.hpp"

#include "../dai_file.hpp"

#include "dai_material.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace daiasset {

namespace {

namespace fs = std::filesystem;
using daijson::Json;

/* When neither the source nor the caller knows: a common size for a wall or a floor. */
const double DEFAULT_TILE_M = 2.0;
const uint32_t MAX_GRAPH_EDGE = 2048;

bool set_map(char (&slot)[DAI_MATFILE_PATH], const std::string &folder, const std::string &file) {
    const std::string path = folder + "/" + file;
    if (path.size() >= sizeof(slot)) return false;
    if (!file.empty()) path.copy(slot, path.size());
    return true;
}

bool add_material(const Entry &entry, Surface *surface, std::string *why) {
    dai_matfile m = dai_matfile_default();
    const std::string orm = surface->file("orm");
    if (!set_map(m.base_color_map, entry.folder(), surface->file("color")) ||
        !set_map(m.orm_map, entry.folder(), orm) || !set_map(m.normal_map, entry.folder(), surface->file("normal")))
        return fail(why, "the id is too long for a material");
    m.color = dai_vec3{ 1, 1, 1 };
    /* numbers multiply their map */
    if (!orm.empty()) m.roughness = m.metallic = 1;
    m.triplanar = 1;
    m.triplanar_scale = (float)entry.tile_m;
    Bytes text(dai_matfile_to_text(&m, nullptr, 0) + 1);
    dai_matfile_to_text(&m, (char *)text.data(), text.size());
    text.pop_back();
    surface->files.push_back({ entry.id + ".daimat", text });
    return true;
}

Json image_node(const char *id, const char *kind, const std::string &file) {
    return Json::object().set("id", id).set("type", "image").set("kind", kind).set("file", file);
}

void add_graph(const Entry &entry, Surface *surface) {
    const uint32_t edge = std::min(MAX_GRAPH_EDGE, std::max(surface->width, surface->height));
    Json nodes = Json::array(), out = Json::object();
    nodes.push(image_node("color", "colour", surface->file("color")));
    out.set("base_color", "color");
    if (!surface->file("orm").empty()) {
        nodes.push(image_node("orm", "data", surface->file("orm")));
        out.set("occlusion", "orm.r").set("roughness", "orm.g").set("metallic", "orm.b");
    }
    if (!surface->file("normal").empty()) {
        nodes.push(image_node("normal", "data", surface->file("normal")));
        out.set("normal", "normal");
    }
    if (entry.relief_m > 0 && !surface->file("height").empty()) {
        nodes.push(image_node("height", "data", surface->file("height")));
        out.set("height", "height");
    }
    const std::string text = Json::object().set("daitex", 1).set("name", entry.name).set("resolution", edge)
                                 .set("tiling_m", entry.tile_m).set("relief_m", entry.relief_m)
                                 .set("nodes", nodes).set("out", out).dump() + "\n";
    surface->files.push_back({ entry.id + ".daitex", Bytes(text.begin(), text.end()) });
}

bool surface_files(const Asset &asset, const Order &order, Installed *out, std::vector<File> *files, std::string *why) {
    Entry &entry = out->entry;
    entry.tile_m = order.tile_m > 0 ? order.tile_m : asset.width_m;
    if (entry.tile_m <= 0) {
        entry.tile_m = DEFAULT_TILE_M;
        out->warnings.push_back("the source gives no size, tile_m is a guess");
    }
    Surface surface;
    if (!make_surface(asset, entry.tile_m, &surface, why)) return false;
    if (surface.width != surface.height)
        out->warnings.push_back("the picture is " + std::to_string(surface.width) + "x" + std::to_string(surface.height) +
                                ", world projection stretches it to a square");
    entry.relief_m = order.relief_m > 0 ? order.relief_m : surface.relief_m;
    if (!add_material(entry, &surface, why)) return false;
    if (order.graph) add_graph(entry, &surface);
    files->swap(surface.files);
    return true;
}

bool sky_files(Asset &asset, Installed *out, std::vector<File> *files, std::string *why) {
    daiimg::HdrPicture sky;
    if (asset.maps.size() != 1) return fail(why, asset.id + " came without its picture");
    Bytes &file = asset.maps[0].file;
    if (!daiimg::read_hdr(file.data(), file.size(), &sky, why)) return false;
    out->light = daiimg::measure_sky(sky);
    files->push_back({ asset.id + ".hdr", std::move(file) });
    return true;
}

bool sound_files(Asset &asset, std::vector<File> *files, std::string *why) {
    if (asset.maps.size() != 1) return fail(why, asset.id + " came without its clip");
    files->push_back({ asset.id + ".wav", std::move(asset.maps[0].file) });
    return true;
}

bool files_of(Asset &asset, const Order &order, Installed *out, std::vector<File> *files, std::string *why) {
    if (asset.kind == Kind::SKY) return sky_files(asset, out, files, why);
    if (asset.kind == Kind::SOUND) return sound_files(asset, files, why);
    if (asset.kind == Kind::MODEL) return make_model(asset, order.triangles, files, &out->models, &out->warnings, why);
    return surface_files(asset, order, out, files, why);
}

/* The list is written first: a crash in between leaves missing files, which
 * asset.restore mends, and never a folder without a licence. */
bool place(Licences &licences, const Entry &entry, const std::vector<File> &files, std::string *why) {
    const std::string folder = licences.folder(entry);
    std::error_code failed;
    const Entry *before = licences.find(entry.source, entry.id);
    if (!before && fs::exists(folder, failed)) return fail(why, folder + " exists, but no licence is known for it");
    if (before)
        for (const std::string &old : before->files) fs::remove(folder + "/" + old, failed);
    fs::create_directories(folder, failed);
    licences.put(entry);
    if (!licences.save(why)) return false;
    for (const File &f : files)
        if (!daifile::write((folder + "/" + f.name).c_str(), f.bytes.data(), f.bytes.size()))
            return fail(why, "cannot write " + folder + "/" + f.name);
    return true;
}

} // namespace

Order order_of(const Entry &e) {
    Order order;
    order.source = e.source;
    order.id = e.id;
    order.resolution_k = e.resolution_k;
    order.tile_m = e.tile_m;
    order.relief_m = e.relief_m;
    order.triangles = e.triangles;
    order.graph = e.graph;
    return order;
}

bool install(const std::string &project, const Order &order, const Fetch &fetch, Installed *out, std::string *why) {
    const Source *source = find_source(order.source);
    if (!source) return fail(why, "no source '" + order.source + "', see asset.sources");
    if (!id_is_valid(order.id)) return fail(why, "'" + order.id + "' is not an asset id");
    Licences licences(project);
    if (!licences.load(why)) return false;

    Request request;
    request.id = order.id;
    request.resolution_k = order.resolution_k;
    Asset asset;
    if (!source->download(request, fetch, &asset, why)) return false;
    Entry &entry = out->entry;
    entry.source = source->name;
    entry.id = asset.id;
    entry.name = asset.name;
    entry.authors = asset.authors;
    entry.licence = source->licence;
    entry.licence_url = source->licence_url;
    entry.page = asset.page;
    entry.kind = asset.kind;
    entry.resolution_k = order.resolution_k;
    entry.triangles = order.triangles;
    entry.graph = order.graph && asset.kind == Kind::SURFACE;

    std::vector<File> files;
    if (!files_of(asset, order, out, &files, why)) return false;
    for (const File &f : files) entry.files.push_back(f.name);
    return place(licences, entry, files, why);
}

} // namespace daiasset

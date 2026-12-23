// texture.* - surfaces from .daitex node graphs. See docs/DAITEX.md.
#include "../contact_sheet.hpp"
#include "../registry.hpp"
#include "../session.hpp"
#include "../text_file.hpp"
#include "../texture_stage.hpp"

#include "dai_material.h"
#include "daitex/library.hpp"
#include "daitex/maps.hpp"
#include "daitex/nodes.hpp"

#include <cstring>

namespace daiagent {
namespace {

const int DEFAULT_WIDTH = 960, DEFAULT_HEIGHT = 480;
const int MIN_EDGE = 16, MAX_EDGE = 4096;

Json params_json(const std::vector<daitex::ParamType> &params) {
    Json list = Json::array();
    for (const daitex::ParamType &p : params)
        list.push(Json::object().set("name", p.key).set("default", (double)p.standard)
                      .set("min", (double)p.lo).set("max", (double)p.hi).set("help", p.help));
    return list;
}

Result texture_nodes(const Args &) {
    Json nodes = Json::array();
    for (const daitex::NodeType &type : daitex::node_types()) {
        Json node = Json::object();
        node.set("type", type.name).set("help", type.help).set("kinds", type.kinds);
        Json channels = Json::array();
        for (const char *channel : type.channels) if (channel) channels.push(channel);
        node.set("channels", channels).set("params", params_json(type.params));
        nodes.push(node);
    }
    Json out = Json::object();
    out.set("graph", params_json(daitex::graph_params())).set("nodes", nodes);
    return Result::success(out);
}

Result texture_templates(const Args &) {
    Json list = Json::array();
    for (const daitex::Template &t : daitex::templates())
        list.push(Json::object().set("name", t.name).set("help", t.help));
    return Result::success(Json::object().set("templates", list));
}

bool names_graph(const std::string &path) {
    const std::string extension = ".daitex";
    return path.size() > extension.size() &&
           path.compare(path.size() - extension.size(), extension.size(), extension) == 0;
}

Result texture_new(const Args &args) {
    const daitex::Template *found = daitex::find_template(args.str("template"));
    if (!found) return Result::fail(code::NOT_FOUND, "no template '" + args.str("template") + "', see texture.templates");
    const std::string out = args.str("out");
    if (!names_graph(out)) return Result::fail(code::BAD_PARAM, "out must end in .daitex");
    if (!write_text(out, found->text)) return Result::fail(code::IO, "cannot write " + out);
    return Result::success(Json::object().set("texture", out).set("template", found->name));
}

struct Baked {
    daitex::Graph graph;
    daitex::Bake maps;
};

Result bake_texture(const Args &args, Baked *baked) {
    std::string error;
    if (!daitex::load_reference(args.str("texture"), "", &baked->graph, &error))
        return Result::fail(code::BAD_PARAM, error);
    baked->graph.resolution = (uint32_t)args.integer("resolution", (int)baked->graph.resolution);
    if (baked->graph.resolution < daitex::MIN_RESOLUTION || baked->graph.resolution > daitex::MAX_RESOLUTION)
        return Result::fail(code::BAD_PARAM, "resolution must be 16..2048");
    if (!daitex::bake(baked->graph, &baked->maps)) return Result::fail(code::BAD_PARAM, "the graph bakes to nothing");
    return Result();
}

Json describe(const Baked &baked) {
    char digest[17];
    std::snprintf(digest, sizeof(digest), "%016llx", (unsigned long long)daitex::digest(baked.maps));
    Json warnings = Json::array();
    for (const std::string &warning : baked.graph.warnings) warnings.push(warning);
    return Json::object().set("resolution", baked.maps.size).set("tiling_m", (double)baked.graph.tiling_m)
        .set("digest", digest).set("warnings", warnings);
}

// Materials name their maps relative to the project's assets folder.
bool inside_assets(const std::string &path, std::string *relative) {
    const std::string folder = "assets/";
    const size_t at = path.rfind(folder);
    if (at == std::string::npos || (at > 0 && path[at - 1] != '/')) return false;
    *relative = path.substr(at + folder.size());
    return true;
}

bool write_material(const std::string &path, const std::string &maps_base, const Baked &baked, std::string *error) {
    dai_matfile material = dai_matfile_default();
    char *const slots[] = { material.base_color_map, material.orm_map, material.normal_map, material.emissive_map };
    const std::vector<daitex::MapFile> &files = daitex::map_files();
    for (size_t i = 0; i < files.size(); ++i) {
        if ((baked.maps.*(files[i].pixels)).empty()) continue;
        std::string relative;
        if (!inside_assets(daitex::map_path(maps_base, files[i].suffix), &relative) ||
            relative.size() >= DAI_MATFILE_PATH) {
            *error = "a material needs its maps in the project's assets/ folder, and a path under 160 letters";
            return false;
        }
        std::memcpy(slots[i], relative.c_str(), relative.size() + 1);
    }
    material.color = dai_vec3{ 1, 1, 1 };
    material.roughness = material.metallic = 1;    // the map alone decides
    material.emissive = baked.maps.emissive.empty() ? 0.0f : 1.0f;
    material.triplanar = 1;
    material.triplanar_scale = baked.graph.tiling_m;
    if (dai_matfile_save(&material, path.c_str()) == DAI_OK) return true;
    *error = "cannot write " + path;
    return false;
}

Result texture_bake(const Args &args) {
    const std::string texture = args.str("texture");
    if (!args.has("out") && !names_graph(texture))
        return Result::fail(code::BAD_PARAM, "a template needs out, the path its maps are named after");
    Baked baked;
    const Result result = bake_texture(args, &baked);
    if (!result.ok) return result;
    const std::string base = args.str("out", texture);
    std::string error;
    if (!daitex::write_maps(baked.maps, base, &error)) return Result::fail(code::IO, error);
    Json out = describe(baked), files = Json::array();
    for (const daitex::MapFile &file : daitex::map_files())
        if (!(baked.maps.*(file.pixels)).empty()) files.push(daitex::map_path(base, file.suffix));
    out.set("maps", files);
    if (args.has("material")) {
        if (!write_material(args.str("material"), base, baked, &error)) return Result::fail(code::BAD_PARAM, error);
        out.set("material", args.str("material"));
    }
    return Result::success(out);
}

Result texture_render(const Args &args) {
    const int width = args.integer("width", DEFAULT_WIDTH), height = args.integer("height", DEFAULT_HEIGHT);
    if (width < MIN_EDGE || height < MIN_EDGE || width > MAX_EDGE || height > MAX_EDGE)
        return Result::fail(code::BAD_PARAM, "width/height must be 16..4096");
    Baked baked;
    const Result result = bake_texture(args, &baked);
    if (!result.ok) return result;
    TextureStage stage;
    std::string error;
    if (!stage.open(width, height, args.str("effects"), &error))
        return Result::fail(code::RENDER, error);
    ContactSheet picture(width, height, 1, 1);
    if (!stage.dress(baked.maps, baked.graph.tiling_m, &error)) return Result::fail(code::RENDER, error);
    if (!stage.draw(picture.pixels)) return Result::fail(code::RENDER, "cannot read the picture back");
    if (!picture.write(args.str("out"))) return Result::fail(code::IO, "cannot write " + args.str("out"));
    return Result::success(describe(baked).set("image", args.str("out")));
}

void register_texture_commands() {
    const Param texture = { "texture", STRING, true, ".daitex file or the name of a template" };
    const Param resolution = { "resolution", INTEGER, false, "pixels per side instead of the graph's own, 16..2048" };
    add_command({ "texture.nodes", "Every .daitex node type with its channels and parameters.", {}, texture_nodes });
    add_command({ "texture.templates", "The surfaces that ship with the engine.", {}, texture_templates });
    add_command({ "texture.new", "Writes a template as a .daitex file to edit.",
                  { { "template", STRING, true, "name from texture.templates" },
                    { "out", STRING, true, ".daitex file to write" } },
                  texture_new, true });
    add_command({ "texture.bake", "Bakes a texture into PNG maps, and into a material that wears them.",
                  { texture, resolution,
                    { "out", STRING, false, "path the maps are named after (default: the .daitex file)" },
                    { "material", STRING, false, ".daimat to write; the maps must lie in the project's assets/" } },
                  texture_bake, true });
    add_command({ "texture.render", "Photographs a texture on a ball and a board into one PNG.",
                  { texture, resolution,
                    { "out", STRING, true, "PNG file to write" },
                    { "width", INTEGER, false, "pixels (default 960)" },
                    { "height", INTEGER, false, "pixels (default 480)" },
                    effects_param() },
                  texture_render, true });
}

DAI_COMMAND_MODULE(register_texture_commands)

}  // namespace
}  // namespace daiagent

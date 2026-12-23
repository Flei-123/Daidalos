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

Result load_texture(const Args &args, daitex::Graph *graph) {
    std::string error;
    if (!daitex::load_reference(args.str("texture"), "", graph, &error)) return Result::fail(code::BAD_PARAM, error);
    const int resolution = args.integer("resolution", (int)graph->resolution);
    if (resolution < (int)daitex::MIN_RESOLUTION || resolution > (int)daitex::MAX_RESOLUTION)
        return Result::fail(code::BAD_PARAM, "resolution must be 16..2048");
    graph->resolution = (uint32_t)resolution;
    return Result();
}

Json describe(const daitex::Graph &graph, uint64_t digest) {
    char text[17];
    std::snprintf(text, sizeof(text), "%016llx", (unsigned long long)digest);
    Json warnings = Json::array();
    for (const std::string &warning : graph.warnings) warnings.push(warning);
    return Json::object().set("resolution", graph.resolution).set("tiling_m", (double)graph.tiling_m)
        .set("digest", text).set("warnings", warnings);
}

// Materials name their maps relative to the project's assets folder.
bool inside_assets(const std::string &path, std::string *relative) {
    const std::string folder = "assets/";
    const size_t at = path.rfind(folder);
    if (at == std::string::npos || (at > 0 && path[at - 1] != '/')) return false;
    *relative = path.substr(at + folder.size());
    return true;
}

// The slots in the order of daitex::map_paths().
std::vector<char *> slots_of(dai_matfile *m, const daitex::Graph &graph) {
    if (graph.detail) return { m->detail_map };
    return { m->base_color_map, m->orm_map, m->normal_map, m->emissive_map };
}

// The map alone decides, at the size it was drawn at.
void wear_surface(dai_matfile *m, const daitex::Graph &graph) {
    m->color = dai_vec3{ 1, 1, 1 };
    m->roughness = m->metallic = 1;
    m->emissive = graph.glows() ? 1.0f : 0.0f;
    m->triplanar = 1;
    m->triplanar_scale = graph.tiling_m;
}

// A detail map joins the material that is there; a surface makes a new one.
bool write_material(const std::string &path, const daitex::Graph &graph, const std::vector<std::string> &maps,
                    std::string *error) {
    dai_matfile material = dai_matfile_default();
    if (graph.detail && dai_matfile_load(&material, path.c_str(), nullptr, 0) != DAI_OK) {
        *error = "a detail map needs a material to join, bake a surface into " + path + " first";
        return false;
    }
    const std::vector<char *> slots = slots_of(&material, graph);
    for (size_t i = 0; i < maps.size(); ++i) {
        std::string relative;
        if (!inside_assets(maps[i], &relative) || relative.size() >= DAI_MATFILE_PATH) {
            *error = "a material needs its maps in the project's assets/ folder, and a path under 160 letters";
            return false;
        }
        std::memcpy(slots[i], relative.c_str(), relative.size() + 1);
    }
    if (!graph.detail) wear_surface(&material, graph);
    else if (material.triplanar) material.detail_repeat = material.triplanar_scale / graph.tiling_m;
    if (dai_matfile_save(&material, path.c_str()) == DAI_OK) return true;
    *error = "cannot write " + path;
    return false;
}

Result texture_bake(const Args &args) {
    const std::string texture = args.str("texture");
    if (!args.has("out") && !names_graph(texture))
        return Result::fail(code::BAD_PARAM, "a template needs out, the path its maps are named after");
    daitex::Graph graph;
    const Result result = load_texture(args, &graph);
    if (!result.ok) return result;
    const std::string base = args.str("out", texture);
    daitex::MapsResult maps;
    std::string error;
    if (!daitex::update_maps(graph, base, &maps, &error)) return Result::fail(code::IO, error);
    const std::vector<std::string> paths = daitex::map_paths(graph, base);
    Json out = describe(graph, maps.digest), files = Json::array();
    for (const std::string &path : paths) files.push(path);
    out.set("baked", maps.baked).set("maps", files);
    if (args.has("material")) {
        if (!write_material(args.str("material"), graph, paths, &error)) return Result::fail(code::BAD_PARAM, error);
        out.set("material", args.str("material"));
    }
    return Result::success(out);
}

Result texture_render(const Args &args) {
    const int width = args.integer("width", DEFAULT_WIDTH), height = args.integer("height", DEFAULT_HEIGHT);
    if (width < MIN_EDGE || height < MIN_EDGE || width > MAX_EDGE || height > MAX_EDGE)
        return Result::fail(code::BAD_PARAM, "width/height must be 16..4096");
    daitex::Graph graph;
    const Result result = load_texture(args, &graph);
    if (!result.ok) return result;
    daitex::Bake maps;
    if (!daitex::bake(graph, &maps)) return Result::fail(code::BAD_PARAM, "the graph bakes to nothing");
    TextureStage stage;
    std::string error;
    if (!stage.open(width, height, args.str("effects"), &error))
        return Result::fail(code::RENDER, error);
    ContactSheet picture(width, height, 1, 1);
    if (!stage.dress(maps, graph.tiling_m, &error)) return Result::fail(code::RENDER, error);
    if (!stage.draw(picture.pixels)) return Result::fail(code::RENDER, "cannot read the picture back");
    if (!picture.write(args.str("out"))) return Result::fail(code::IO, "cannot write " + args.str("out"));
    return Result::success(describe(graph, daitex::digest(maps)).set("image", args.str("out")));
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
    add_command({ "texture.bake", "Brings a texture's PNG maps up to date, and writes a material that wears them.",
                  { texture, resolution,
                    { "out", STRING, false, "path the maps are named after (default: the .daitex file)" },
                    { "material", STRING, false, ".daimat to write, or to add a detail map to; the maps must lie in the project's assets/" } },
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

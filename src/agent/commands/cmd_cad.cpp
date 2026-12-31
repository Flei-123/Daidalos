// cad.* - exact parts from sketches: build, export, measure, look. See docs/CAD.md.
#include "../cad_report.hpp"
#include "../cad_script.hpp"
#include "../registry.hpp"
#include "../session.hpp"
#include "../text_file.hpp"

#include "cad/export/export.hpp"
#include "dai_temp_dir.hpp"

#include <algorithm>

namespace daiagent {
namespace {

const double VIEW_SIZE = 1.0;       /* metres the longest side of a part is photographed at */

/* The recipe of "part" with the "set" overrides, built. */
Result built_part(const Args &args, daicad::Part &part) {
    std::map<std::string, double> set;
    if (!number_members(args.raw("set"), set)) return Result::fail(code::BAD_PARAM, "set is {\"name\": number, ...}");
    std::string recipe, error;
    if (!read_text(args.str("part"), &recipe)) return Result::fail(code::IO, "cannot read " + args.str("part"));
    if (!daicad::build_part(recipe, set, part, &error)) return Result::fail(code::BAD_PARAM, error);
    return Result();
}

Result build_script(const Args &args) {
    std::map<std::string, double> set;
    if (!number_members(args.raw("set"), set)) return Result::fail(code::BAD_PARAM, "set is {\"name\": number, ...}");
    std::string text, error;
    const std::string path = args.str("script");
    if (!read_text(path, &text)) return Result::fail(code::IO, "cannot read " + path);
    Json parts = Json::array();
    if (!run_cad_script(text, path, args.str("dir", parent_dir(path)), set, parts, &error))
        return Result::fail(code::SCRIPT, error);
    Json out = Json::object();
    out.set("parts", parts);
    return Result::success(out);
}

Result cad_build(const Args &args) {
    if (args.has("part") == args.has("script")) return Result::fail(code::BAD_PARAM, "give \"part\" or \"script\"");
    if (args.has("script")) return build_script(args);
    daicad::Part part;
    Result result = built_part(args, part);
    if (!result.ok) return result;
    std::vector<std::string> files;
    const daijson::Value *list = args.raw("save");
    for (size_t i = 0; list && i < list->size(); ++i) {
        const std::string file = list->at(i)->string();
        std::string error;
        if (!make_parent_dirs(file)) return Result::fail(code::IO, "cannot create the folder of " + file);
        if (!daicad::save_part(part, file, &error)) return Result::fail(code::IO, error);
        files.push_back(file);
    }
    return Result::success(part_report(part, files));
}

/* model.render does the photographing; the part is scaled to a size its stage,
 * lights and camera are made for. */
Result photograph(const Args &args, const std::string &glb) {
    Json request = Json::object();
    request.set("model", glb);
    for (const char *name : { "out", "views", "width", "height", "columns", "away", "effects" })
        if (args.has(name)) request.set(name, Json::from(args.raw(name)));
    const std::string text = request.dump();
    daijson::Document parsed;
    std::string error;
    if (!parsed.parse(text.data(), text.size(), &error)) return Result::fail(code::BAD_PARAM, error);
    return dispatch("model.render", parsed.root());
}

Result cad_render(const Args &args) {
    daicad::Part part;
    Result result = built_part(args, part);
    if (!result.ok) return result;
    const daicad::V3 size = daicad::sub(part.measures.high, part.measures.low);
    const double longest = std::max({ size.x, size.y, size.z });
    const dai::TempDir scratch("dai-cad");
    if (!scratch.ok()) return Result::fail(code::IO, "no temporary folder");
    const std::string glb = scratch.file("part.glb");
    std::string error;
    if (!daicad::write_part_glb(part, glb, VIEW_SIZE / longest, &error)) return Result::fail(code::IO, error);
    result = photograph(args, glb);
    if (!result.ok) return result;
    Json out = part_report(part, { args.str("out") });
    out.set("shown_at_mm_per_metre", longest / VIEW_SIZE);
    return Result::success(out);
}

const Param PART = { "part", STRING, false, "part recipe, JSON (docs/CAD.md)" };
const Param SET = { "set", OBJECT, false, "{\"width\": 80}: replaces the recipe's params" };

void register_cad_commands() {
    add_command({ "cad.build",
                  "Builds an exact CAD part (mm) from a recipe or a kit.cad script: volume, mass, box; writes STEP, STL, GLB.",
                  { PART,
                    { "script", STRING, false, "JavaScript file using kit.cad, instead of part" },
                    SET,
                    { "save", ARRAY, false, "files to write for a part: .step, .stl, .glb" },
                    { "dir", STRING, false, "folder a script's save() writes into (default: the script's)" } },
                  cad_build, true });
    add_command({ "cad.render",
                  "Builds a CAD part and photographs it from several sides into one PNG.",
                  { { "part", STRING, true, "part recipe, JSON (docs/CAD.md)" },
                    { "out", STRING, true, "PNG file to write" },
                    SET,
                    { "views", ARRAY, false, "[[yaw,pitch],...] in degrees (default: four sides and above)" },
                    { "away", NUMBER, false, "distance, times the one that fills the picture" },
                    { "width", INTEGER, false, "pixels per picture (default 640)" },
                    { "height", INTEGER, false, "pixels per picture (default 480)" },
                    { "columns", INTEGER, false, "pictures per row (default 3)" },
                    effects_param() },
                  cad_render, true });
}

DAI_COMMAND_MODULE(register_cad_commands)

}  // namespace
}  // namespace daiagent

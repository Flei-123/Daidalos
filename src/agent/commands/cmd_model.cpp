// model.* - 3D models made from a recipe, without Blender. See docs/MODELLING.md.
#include "../contact_sheet.hpp"
#include "../face_order.hpp"
#include "../hitbox/box_fit.hpp"
#include "../hitbox/model_hitbox.hpp"
#include "../model_stage.hpp"
#include "../registry.hpp"
#include "../session.hpp"
#include "../text_file.hpp"

#include "dai_modelling.h"

namespace daiagent {
namespace {

const int DEFAULT_WIDTH = 640, DEFAULT_HEIGHT = 480;
const int MIN_EDGE = 16, MAX_EDGE = 4096;
const int MAX_PICTURES = 64;
const double MIN_AWAY = 0.1, MAX_AWAY = 100;
const StageShot DEFAULT_VIEWS[] = { { 30, 12, -1, 0 }, { 100, 5, -1, 0 }, { 200, 18, -1, 0 },
                                    { 320, 8, -1, 0 }, { 45, 55, -1, 0 } };
const StageShot DEFAULT_CLIP_VIEW = { 15, 10, -1, 0 };

Result report_result(dai_result status, char *report, const char *error) {
    if (status != DAI_OK) return Result::fail(code::BAD_PARAM, error);
    Result result = Result::success(Json::raw(report));
    dai_modelling_free(report);
    return result;
}

// The recipe's own word ("hitbox": false for decoration) beats the argument,
// which beats what the project asks for.
Result fit_hitbox(const Args &args, const std::string &recipe, Result built) {
    const std::string out = args.str("out");
    daijson::Document doc;
    std::string error;
    const daijson::Value *wish = doc.parse(recipe.data(), recipe.size(), &error) && doc.root()
                                     ? doc.root()->get("hitbox") : nullptr;
    const bool decoration = wish && !wish->boolean;
    if (decoration || !args.flag("hitbox", daihitbox::project_wants_hitboxes(out))) {
        daihitbox::remove_hitbox(out);
        return built;
    }
    std::vector<dai_compound_part> parts;
    if (!daihitbox::write_hitbox(out, daihitbox::DEFAULT_TOLERANCE, &parts, &error)) return Result::fail(code::IO, error);
    // The report arrives as text; it is read again to add a member.
    const std::string report = built.data.dump();
    daijson::Document reread;
    if (reread.parse(report.data(), report.size(), &error)) {
        built.data = Json::from(reread.root());
        built.data.set("hitboxShapes", (int)parts.size());
    }
    return built;
}

Result model_build(const Args &args) {
    std::string recipe;
    if (!read_text(args.str("recipe"), &recipe))
        return Result::fail(code::IO, "cannot read " + args.str("recipe"));
    char error[512] = { 0 };
    char *report = nullptr;
    const dai_result status = dai_modelling_build(recipe.c_str(), recipe.size(),
                                                  parent_dir(args.str("recipe")).c_str(), args.str("out").c_str(),
                                                  &report, error, sizeof(error));
    Result result = report_result(status, report, error);
    if (!result.ok) return result;
    return fit_hitbox(args, recipe, std::move(result));
}

Result model_check(const Args &args) {
    char error[512] = { 0 };
    char *report = nullptr;
    const dai_result status = dai_modelling_check_file(args.str("model").c_str(), &report, error, sizeof(error));
    return report_result(status, report, error);
}

Result requested_views(const Args &args, std::vector<StageShot> &views) {
    const daijson::Value *list = args.raw("views");
    if (!list) {
        views.assign(std::begin(DEFAULT_VIEWS), std::end(DEFAULT_VIEWS));
        return Result();
    }
    for (const daijson::Value *v : list->items) {
        if (v->size() != 2) return Result::fail(code::BAD_PARAM, "every view is [yaw, pitch] in degrees");
        views.push_back({ (float)v->at(0)->num(), (float)v->at(1)->num(), -1, 0 });
    }
    if (views.empty() || views.size() > MAX_PICTURES)
        return Result::fail(code::BAD_PARAM, "between 1 and 64 views");
    return Result();
}

// A clip is filmed from one view at evenly spaced moments of one loop.
Result clip_shots(const Args &args, const dai_model *model, std::vector<StageShot> &shots) {
    const std::string name = args.str("clip");
    const int frames = args.integer("frames", 4);
    if (frames < 1 || frames > MAX_PICTURES) return Result::fail(code::BAD_PARAM, "frames must be 1..64");
    for (uint32_t i = 0; i < dai_model_animation_count(model); ++i) {
        const dai_animation_info info = dai_model_animation_at(model, i);
        if (name != info.name) continue;
        const StageShot view = args.has("views") ? shots.front() : DEFAULT_CLIP_VIEW;
        shots.clear();
        for (int f = 0; f < frames; ++f)
            shots.push_back({ view.yaw, view.pitch, (int)i, info.duration * f / frames });
        return Result();
    }
    return Result::fail(code::NOT_FOUND, "the model has no clip named '" + name + "'");
}

Result film(ModelStage &stage, const std::vector<StageShot> &shots, const Args &args) {
    ContactSheet sheet(stage.width(), stage.height(), shots.size(), args.integer("columns", 3));
    std::vector<uint8_t> tile;
    for (size_t i = 0; i < shots.size(); ++i) {
        if (!stage.draw(shots[i], tile)) return Result::fail(code::RENDER, "cannot read the picture back");
        sheet.place(i, tile);
    }
    if (!sheet.write(args.str("out"))) return Result::fail(code::IO, "cannot write " + args.str("out"));
    const dai_model_info info = dai_model_get_info(stage.model());
    Json clips = Json::array();
    for (uint32_t i = 0; i < dai_model_animation_count(stage.model()); ++i)
        clips.push(dai_model_animation_at(stage.model(), i).name);
    Json out = Json::object();
    out.set("image", args.str("out")).set("pictures", (int)shots.size()).set("columns", sheet.columns)
       .set("triangles", info.triangles).set("joints", info.joints).set("clips", clips)
       .set("texture_mb", stage.texture_mb()).set("gpu_ms", stage.gpu_ms());
    return Result::success(out);
}

Result model_render(const Args &args) {
    const int width = args.integer("width", DEFAULT_WIDTH), height = args.integer("height", DEFAULT_HEIGHT);
    if (width < MIN_EDGE || height < MIN_EDGE || width > MAX_EDGE || height > MAX_EDGE)
        return Result::fail(code::BAD_PARAM, "width/height must be 16..4096");
    std::vector<StageShot> shots;
    Result result = requested_views(args, shots);
    if (!result.ok) return result;
    ModelStage stage;
    std::string error;
    if (!stage.open(args.str("model"), width, height, &error)) return Result::fail(code::RENDER, error);
    if (!stage.set_effects(args.str("effects"), &error))
        return Result::fail(code::BAD_PARAM, error + " (names: docs/RENDERING.md)");
    if (args.has("focus")) {
        dai_vec3 centre{};
        const float radius = (float)args.num("radius", 0);
        if (!args.vec3("focus", &centre) || radius <= 0)
            return Result::fail(code::BAD_PARAM, "focus is [x,y,z] and needs a radius > 0");
        stage.focus(centre, radius);
    }
    const double away = args.num("away", 1);
    if (away < MIN_AWAY || away > MAX_AWAY) return Result::fail(code::BAD_PARAM, "away is 0.1..100");
    stage.step_back((float)away);
    if (args.has("clip")) {
        result = clip_shots(args, stage.model(), shots);
        if (!result.ok) return result;
    }
    daiface::Order face;
    result = face_order(args.str("face"), &face);
    if (!result.ok) return result;
    for (StageShot &s : shots) s.face = face;
    return film(stage, shots, args);
}

void register_model_commands() {
    add_command({ "model.build",
                  "Builds a model recipe into a textured, rigged .glb and reports the mesh check.",
                  { { "recipe", STRING, true, "recipe JSON file (docs/MODELLING.md)" },
                    { "out", STRING, true, ".glb to write, LODs included" },
                    { "hitbox", BOOLEAN, false, "fit a hitbox (default: as the project says, docs/SCENE_CHECK.md)" } },
                  model_build, true });
    add_command({ "model.check",
                  "Holes, non-manifold edges, triangle count and stretched UVs of a .glb, with locations.",
                  { { "model", STRING, true, ".glb file" } }, model_check });
    add_command({ "model.render",
                  "Photographs a .glb from several sides, or frames of one animation clip, into one PNG.",
                  { { "model", STRING, true, ".glb file" },
                    { "out", STRING, true, "PNG file to write" },
                    { "views", ARRAY, false, "[[yaw,pitch],...] in degrees (default: four sides and above)" },
                    { "clip", STRING, false, "animation clip to film instead" },
                    { "frames", INTEGER, false, "pictures of the clip (default 4)" },
                    { "face", STRING, false, "an expression or channels: 'happy', 'jawOpen=0.6 eyeBlinkLeft=1' (docs/PEOPLE.md)" },
                    { "focus", ARRAY, false, "[x,y,z] to look at a detail" },
                    { "radius", NUMBER, false, "size of the detail in metres" },
                    { "away", NUMBER, false, "distance, times the one that fills the picture: 0.3 for a detail, 10 for a level of detail (default 1)" },
                    { "width", INTEGER, false, "pixels per picture (default 640)" },
                    { "height", INTEGER, false, "pixels per picture (default 480)" },
                    { "columns", INTEGER, false, "pictures per row (default 3)" },
                    effects_param() },
                  model_render, true });
}

DAI_COMMAND_MODULE(register_model_commands)

}  // namespace
}  // namespace daiagent

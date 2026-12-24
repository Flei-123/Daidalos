// render.* - pictures of the running game, without any editor panel.
#include "../contact_sheet.hpp"
#include "../scene_file.hpp"
#include "../sim_input.hpp"
#include "../view_params.hpp"

#include <cmath>

namespace daiagent {
namespace {

const int DEFAULT_SHOT_WIDTH = 960, DEFAULT_SHOT_HEIGHT = 540;
const int DEFAULT_TILE_WIDTH = 480, DEFAULT_TILE_HEIGHT = 270;
const int MAX_TILES = 64;

Result prepare(const Args &args, int width, int height) {
    Result result = ensure_session(args);
    if (!result.ok) return result;
    result = size_picture(args, width, height);
    return result.ok ? apply_effects(args) : result;
}

Result draw(const Args &args) {
    daigame::Camera camera;
    Result result = pick_camera(args, &camera);
    if (!result.ok) return result;
    if (!daigame::render_frame(camera, 1.0f, args.flag("hud", true), true))
        return Result::fail(code::RENDER, dai_render_last_error(daigame::renderer()));
    return Result();
}

Result render_shot(const Args &args) {
    Result result = prepare(args, DEFAULT_SHOT_WIDTH, DEFAULT_SHOT_HEIGHT);
    if (!result.ok) return result;
    InputPlan plan;
    result = plan.parse(args);
    if (!result.ok) return result;
    plan.run(0, args.integer("ticks", 0));
    plan.finish();
    result = draw(args);
    if (!result.ok) return result;
    const std::string out_path = args.str("out");
    if (dai_render_write_png(daigame::renderer(), out_path.c_str()) != DAI_OK)
        return Result::fail(code::IO, "cannot write " + out_path);
    Json out = Json::object();
    out.set("image", out_path).set("tick", current_tick()).set("errors", new_errors());
    return Result::success(out);
}

// The sample ticks: an explicit list, or `frames` pictures `every` ticks apart.
std::vector<int> sample_ticks(const Args &args) {
    std::vector<int> ticks;
    if (const daijson::Value *list = args.raw("ticks")) {
        for (const daijson::Value *t : list->items) ticks.push_back(t->integer(0));
        return ticks;
    }
    const int frames = args.integer("frames", 8), every = args.integer("every", 15);
    for (int i = 0; i < frames && i < MAX_TILES; ++i) ticks.push_back(i * every);
    return ticks;
}

Result render_sheet(const Args &args) {
    const std::vector<int> ticks = sample_ticks(args);
    if (ticks.empty() || ticks.size() > MAX_TILES)
        return Result::fail(code::BAD_PARAM, "between 1 and 64 pictures per sheet");
    for (size_t i = 0; i < ticks.size(); ++i)
        if (ticks[i] < 0 || (i && ticks[i] < ticks[i - 1]))
            return Result::fail(code::BAD_PARAM, "ticks must be ascending");
    Result result = prepare(args, DEFAULT_TILE_WIDTH, DEFAULT_TILE_HEIGHT);
    if (!result.ok) return result;
    InputPlan plan;
    result = plan.parse(args);
    if (!result.ok) return result;
    dai_renderer *r = daigame::renderer();
    ContactSheet sheet(dai_render_width(r), dai_render_height(r), ticks.size(), args.integer("columns", 4));
    std::vector<uint8_t> tile(sheet.tile_bytes());
    int done = 0;
    for (size_t i = 0; i < ticks.size(); ++i) {
        plan.run(done, ticks[i]);
        done = ticks[i];
        result = draw(args);
        if (!result.ok) return result;
        if (dai_render_readback(r, tile.data(), tile.size()) != DAI_OK)
            return Result::fail(code::RENDER, dai_render_last_error(r));
        sheet.place(i, tile);
    }
    plan.finish();
    const std::string out_path = args.str("out");
    if (!sheet.write(out_path)) return Result::fail(code::IO, "cannot write " + out_path);
    Json order = Json::array();
    for (int t : ticks) order.push(t);
    Json out = Json::object();
    out.set("image", out_path).set("columns", sheet.columns).set("ticks", order)
       .set("tick", current_tick()).set("errors", new_errors());
    return Result::success(out);
}

std::vector<Param> picture_params() {
    return join_params(join_params({ { "out", STRING, true, "PNG file to write" } }, view_params()),
                       { effects_param(), { "hud", BOOLEAN, false, "draw the game's HUD (default true)" } });
}

void register_render_commands() {
    add_command({ "render.shot", "One clean picture (960x540 unless sized), optionally after stepping.",
                  join_params(join_params(join_params(session_params(), picture_params()),
                      { { "ticks", INTEGER, false, "ticks to step before the picture" } }),
                      input_params()),
                  render_shot, true });
    add_command({ "render.sheet", "Several moments of one run in a single contact sheet (480x270 per picture).",
                  join_params(join_params(join_params(session_params(), picture_params()), {
                      { "ticks", ARRAY, false, "ascending tick offsets, e.g. [0,30,90]" },
                      { "frames", INTEGER, false, "without ticks: number of pictures (default 8)" },
                      { "every", INTEGER, false, "without ticks: ticks between them (default 15)" },
                      { "columns", INTEGER, false, "pictures per row (default 4)" } }),
                      input_params()),
                  render_sheet, true });
}

DAI_COMMAND_MODULE(register_render_commands)

}  // namespace
}  // namespace daiagent

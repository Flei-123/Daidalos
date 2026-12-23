// render.* - pictures of the running game, without any editor panel.
#include "../scene_file.hpp"
#include "../sim_input.hpp"

#include <cmath>
#include <cstring>

namespace daiimg {   // src/dai_image.cpp
bool write_png_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h);
}

namespace daiagent {
namespace {

const int DEFAULT_SHOT_WIDTH = 960, DEFAULT_SHOT_HEIGHT = 540;
const int DEFAULT_TILE_WIDTH = 480, DEFAULT_TILE_HEIGHT = 270;
const int MAX_TILES = 64;
const int MAX_EDGE = 4096;

Result camera_from_node(const std::string &name, daigame::Camera *out) {
    const dai_node node = dai_doc_find(daigame::document(), name.c_str());
    dai_quat rot{ 0, 0, 0, 1 };
    if (!node || !daigame::live_transform(node, &out->eye, &rot))
        return Result::fail(code::NOT_FOUND, "no node named '" + name + "'");
    // Rotating (0,0,-1) by the quaternion.
    const dai_vec3 dir{ -2 * (rot.x * rot.z + rot.w * rot.y), -2 * (rot.y * rot.z - rot.w * rot.x),
                        -(1 - 2 * (rot.x * rot.x + rot.y * rot.y)) };
    out->look = dai_vec3{ out->eye.x + dir.x, out->eye.y + dir.y, out->eye.z + dir.z };
    return Result();
}

// Resolved for every picture, so a camera that moves is followed.
Result pick_camera(const Args &args, daigame::Camera *out) {
    const std::string which = args.str("camera", "game");
    if (which == "game") *out = daigame::game_camera();
    else if (which == "fit") *out = daigame::framing_camera();
    else {
        Result found = camera_from_node(which, out);
        if (!found.ok) return found;
    }
    dai_vec3 v{};
    if (args.vec3("eye", &v)) out->eye = v;
    if (args.vec3("target", &v)) out->look = v;
    out->fov = (float)args.num("fov", out->fov);
    return Result();
}

Result prepare(const Args &args, int width, int height) {
    Result result = ensure_session(args);
    if (!result.ok) return result;
    dai_renderer *r = daigame::renderer();
    if (!r) return Result::fail(code::RENDER, session().render_error);
    width = args.integer("width", width);
    height = args.integer("height", height);
    if (width < 16 || height < 16 || width > MAX_EDGE || height > MAX_EDGE)
        return Result::fail(code::BAD_PARAM, "width/height must be 16..4096");
    if ((uint32_t)width != dai_render_width(r) || (uint32_t)height != dai_render_height(r))
        if (dai_render_resize(r, (uint32_t)width, (uint32_t)height) != DAI_OK)
            return Result::fail(code::RENDER, dai_render_last_error(r));
    return apply_effects(args);
}

Result draw(const Args &args) {
    daigame::Camera camera;
    Result result = pick_camera(args, &camera);
    if (!result.ok) return result;
    if (!daigame::render_frame(camera, 1.0f, args.flag("hud", true)))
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

struct Sheet {
    uint32_t tile_w, tile_h, columns, rows;
    std::vector<uint8_t> pixels;

    void place(size_t index, const std::vector<uint8_t> &tile) {
        const size_t x = (index % columns) * tile_w, y = (index / columns) * tile_h;
        for (uint32_t row = 0; row < tile_h; ++row)
            std::memcpy(&pixels[((y + row) * tile_w * columns + x) * 4],
                        &tile[(size_t)row * tile_w * 4], (size_t)tile_w * 4);
    }
};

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
    Sheet sheet{ dai_render_width(r), dai_render_height(r), 0, 0, {} };
    sheet.columns = (uint32_t)std::fmax(1, args.integer("columns", 4));
    if (sheet.columns > ticks.size()) sheet.columns = (uint32_t)ticks.size();
    sheet.rows = (uint32_t)((ticks.size() + sheet.columns - 1) / sheet.columns);
    sheet.pixels.assign((size_t)sheet.tile_w * sheet.columns * sheet.tile_h * sheet.rows * 4, 0);
    std::vector<uint8_t> tile((size_t)sheet.tile_w * sheet.tile_h * 4);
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
    if (!daiimg::write_png_rgb(out_path.c_str(), sheet.pixels.data(), sheet.tile_w * sheet.columns,
                               sheet.tile_h * sheet.rows))
        return Result::fail(code::IO, "cannot write " + out_path);
    Json order = Json::array();
    for (int t : ticks) order.push(t);
    Json out = Json::object();
    out.set("image", out_path).set("columns", sheet.columns).set("ticks", order)
       .set("tick", current_tick()).set("errors", new_errors());
    return Result::success(out);
}

std::vector<Param> picture_params() {
    return { { "out", STRING, true, "PNG file to write" },
             { "camera", STRING, false, "game (default), fit (frames everything) or a node name" },
             { "eye", ARRAY, false, "[x,y,z] camera position override" },
             { "target", ARRAY, false, "[x,y,z] look-at override" },
             { "fov", NUMBER, false, "vertical field of view in degrees" },
             { "width", INTEGER, false, "pixels (shot 960, sheet tile 480)" },
             { "height", INTEGER, false, "pixels (shot 540, sheet tile 270)" },
             effects_param(),
             { "hud", BOOLEAN, false, "draw the game's HUD (default true)" } };
}

void register_render_commands() {
    add_command({ "render.shot", "One clean picture, optionally after stepping.",
                  join_params(join_params(join_params(session_params(), picture_params()),
                      { { "ticks", INTEGER, false, "ticks to step before the picture" } }),
                      input_params()),
                  render_shot, true });
    add_command({ "render.sheet", "Several moments of one run in a single contact sheet.",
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

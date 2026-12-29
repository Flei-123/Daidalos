#include "view_params.hpp"

#include "scene_file.hpp"

namespace daiagent {
namespace {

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

}  // namespace

std::vector<Param> view_params() {
    return { { "camera", STRING, false, "game (default), fit (frames everything) or a node name" },
             { "eye", ARRAY, false, "[x,y,z] camera position override" },
             { "target", ARRAY, false, "[x,y,z] look-at override" },
             { "fov", NUMBER, false, "vertical field of view in degrees" },
             { "width", INTEGER, false, "pixels" },
             { "height", INTEGER, false, "pixels" },
             { "occlusion", BOOLEAN, false, "false draws what is behind walls too (default true)" } };
}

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
    if (daigame::renderer()) dai_render_occlusion(daigame::renderer(), args.flag("occlusion", true));
    return Result();
}

Result size_picture(const Args &args, int width, int height) {
    dai_renderer *r = daigame::renderer();
    if (!r) return Result::fail(code::RENDER, session().render_error);
    width = args.integer("width", width);
    height = args.integer("height", height);
    if (width < 16 || height < 16 || width > MAX_EDGE || height > MAX_EDGE)
        return Result::fail(code::BAD_PARAM, "width/height must be 16..4096");
    // Before the ticks: behaviours lay their words out for the picture that is asked for.
    daigame::set_picture_size(width, height);
    if ((uint32_t)width == dai_render_width(r) && (uint32_t)height == dai_render_height(r)) return Result();
    if (dai_render_resize(r, (uint32_t)width, (uint32_t)height) != DAI_OK)
        return Result::fail(code::RENDER, dai_render_last_error(r));
    return Result();
}

}  // namespace daiagent

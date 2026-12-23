#include "texture_stage.hpp"

#include "studio.hpp"

namespace daiagent {
namespace {

const float FOV = 32.0f;
// All in tiles.
const float BALL_RADIUS = 0.75f, BOARD_HALF = 0.75f, BOARD_THICKNESS = 0.05f, GAP = 0.12f;
const float CAMERA_DISTANCE = 4.1f, CAMERA_HEIGHT = 1.25f, FLOOR_HALF = 12.0f;

const dai_quat UPRIGHT = { 0, 0, 0, 1 };

dai_render_instance prop(dai_mesh mesh, dai_vec3 position, dai_vec3 scale) {
    dai_render_instance instance{};
    instance.mesh = mesh;
    instance.position = position;
    instance.rotation = UPRIGHT;
    instance.scale = scale;
    instance.color = dai_vec3{ 1, 1, 1 };
    instance.roughness = 1;
    return instance;
}

}  // namespace

TextureStage::~TextureStage() {
    if (renderer_) dai_render_destroy(renderer_);
}

bool TextureStage::open(uint32_t width, uint32_t height, const std::string &effects, std::string *error) {
    renderer_ = open_studio(width, height, error);
    return renderer_ && set_studio_effects(renderer_, effects, error);
}

bool TextureStage::dress(const daitex::Bake &maps, float tiling_m, std::string *error) {
    tile_ = tiling_m;
    dai_material_desc desc = dai_material_desc_default();
    const uint32_t size = maps.size;
    desc.base_color_tex = dai_render_texture_create(renderer_, maps.base_color.data(), size, size, DAI_TEXTURE_COLOR_MAP);
    desc.orm_tex = dai_render_texture_create(renderer_, maps.orm.data(), size, size, DAI_TEXTURE_DATA_MAP);
    desc.normal_tex = dai_render_texture_create(renderer_, maps.normal.data(), size, size, DAI_TEXTURE_NORMAL_MAP);
    desc.metallic = desc.roughness = 1;      // the map alone decides
    if (!maps.emissive.empty()) {
        desc.emissive_tex = dai_render_texture_create(renderer_, maps.emissive.data(), size, size, DAI_TEXTURE_COLOR_MAP);
        desc.emissive = dai_vec3{ 1, 1, 1 };
    }
    desc.flags = DAI_MAT_TRIPLANAR;
    desc.triplanar_scale = tile_;
    material_ = dai_render_material_create(renderer_, &desc);
    if (!material_) *error = dai_render_last_error(renderer_);
    light_studio(renderer_, tile_ * 3);
    return material_ != 0;
}

bool TextureStage::draw(std::vector<uint8_t> &rgba) {
    const float t = tile_, side = (BALL_RADIUS + GAP) * t;
    dai_render_instance ball = prop(DAI_MESH_SPHERE, dai_vec3{ -side, BALL_RADIUS * t, 0 },
                                    dai_vec3{ BALL_RADIUS * t, BALL_RADIUS * t, BALL_RADIUS * t });
    dai_render_instance board = prop(DAI_MESH_BOX, dai_vec3{ side, BOARD_HALF * t, 0 },
                                     dai_vec3{ BOARD_HALF * t, BOARD_HALF * t, BOARD_THICKNESS * t });
    dai_render_instance ground = prop(DAI_MESH_PLANE, dai_vec3{ 0, 0, 0 },
                                      dai_vec3{ FLOOR_HALF * t, 1, FLOOR_HALF * t });
    ball.material = board.material = material_;
    ground.color = dai_vec3{ 0.11f, 0.11f, 0.09f };
    dai_render_camera(renderer_, dai_vec3{ 0, CAMERA_HEIGHT * t, CAMERA_DISTANCE * t },
                      dai_vec3{ 0, BALL_RADIUS * t, 0 }, dai_vec3{ 0, 1, 0 }, FOV, t * 0.05f, t * 30);
    const dai_render_instance list[] = { ball, board, ground };
    dai_render_frame(renderer_, list, 3);
    return read_studio(renderer_, rgba);
}

}  // namespace daiagent

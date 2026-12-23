#include "model_stage.hpp"

#include "dai_effects.h"

#include <algorithm>
#include <cmath>

namespace daiagent {
namespace {

const float PI = 3.14159265f;
const float FOV = 32.0f;
const uint32_t SHADOW_SIZE = 4096;
const uint32_t MAX_INSTANCES = 64;

float radians(float degrees) { return degrees * PI / 180; }

}  // namespace

ModelStage::~ModelStage() {
    if (model_) dai_model_release(renderer_, model_);
    if (renderer_) dai_render_destroy(renderer_);
}

bool ModelStage::open(const std::string &glb, uint32_t width, uint32_t height, std::string *error) {
    dai_render_desc desc{};
    desc.width = width;
    desc.height = height;
    desc.msaa = 4;
    desc.shadow_size = SHADOW_SIZE;
    char message[256] = { 0 };
    renderer_ = dai_render_create(&desc, message, sizeof(message));
    if (renderer_) model_ = dai_gltf_load(renderer_, glb.c_str(), message, sizeof(message));
    if (!model_) {
        *error = message;
        return false;
    }
    const dai_model_info info = dai_model_get_info(model_);
    const dai_vec3 lo = info.bounds_min, hi = info.bounds_max;
    centre_ = dai_vec3{ (lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2 };
    half_ = dai_vec3{ (hi.x - lo.x) / 2, (hi.y - lo.y) / 2, (hi.z - lo.z) / 2 };
    radius_ = std::sqrt(half_.x * half_.x + half_.y * half_.y + half_.z * half_.z);
    floor_ = std::min(0.0f, lo.y);
    joints_ = info.joints;
    light();
    return true;
}

bool ModelStage::set_effects(const std::string &text, std::string *error) {
    dai_effects effects = {};
    int quality = DAI_QUALITY_MEDIUM;
    char message[256] = { 0 };
    if (!dai_effects_parse(text.c_str(), &effects, &quality, message, sizeof(message))) {
        *error = message;
        return false;
    }
    dai_render_quality(renderer_, quality);
    dai_render_effects(renderer_, &effects);
    return true;
}

void ModelStage::focus(dai_vec3 centre, float radius) {
    centre_ = centre;
    radius_ = radius;
    half_ = dai_vec3{ 0, 0, 0 };
    dai_render_shadow_extent(renderer_, radius_ * 1.6f);
}

void ModelStage::light() {
    dai_render_sun(renderer_, dai_vec3{ 0.45f, 0.75f, 0.5f }, dai_vec3{ 1.0f, 0.95f, 0.86f }, 1.7f);
    dai_render_ambient(renderer_, dai_vec3{ 0.55f, 0.66f, 0.85f }, dai_vec3{ 0.28f, 0.24f, 0.2f }, 0.6f);
    dai_render_sky(renderer_, 0);
    dai_render_clear_color(renderer_, 0.32f, 0.38f, 0.46f);
    dai_render_fog(renderer_, 0.0f, dai_vec3{ 0, 0, 0 });
    dai_render_exposure(renderer_, 1.0f);
    dai_render_shadow_extent(renderer_, radius_ * 1.6f);
}

// The nearest distance at which every corner of the box is inside the frame.
float ModelStage::framing_distance(float yaw, float pitch) const {
    if (half_.x <= 0) return radius_ / std::sin(radians(FOV) / 2) * 1.1f;
    const float tan_v = std::tan(radians(FOV) / 2), tan_h = tan_v * width() / height();
    const float back[3] = { std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
    const float right[3] = { std::cos(yaw), 0, -std::sin(yaw) };
    const float up[3] = { -std::sin(yaw) * std::sin(pitch), std::cos(pitch), -std::cos(yaw) * std::sin(pitch) };
    float distance = 0;
    for (int corner = 0; corner < 8; ++corner) {
        const float c[3] = { corner & 1 ? half_.x : -half_.x, corner & 2 ? half_.y : -half_.y,
                             corner & 4 ? half_.z : -half_.z };
        const float near = c[0] * back[0] + c[1] * back[1] + c[2] * back[2];
        const float x = std::fabs(c[0] * right[0] + c[2] * right[2]);
        const float y = std::fabs(c[0] * up[0] + c[1] * up[1] + c[2] * up[2]);
        distance = std::max({ distance, x / tan_h + near, y / tan_v + near });
    }
    return distance * 1.04f;
}

bool ModelStage::draw(const StageShot &shot, std::vector<uint8_t> &rgba) {
    const float yaw = radians(shot.yaw), pitch = radians(shot.pitch);
    const float distance = framing_distance(yaw, pitch);
    const dai_vec3 eye{ centre_.x + distance * std::sin(yaw) * std::cos(pitch),
                        centre_.y + distance * std::sin(pitch),
                        centre_.z + distance * std::cos(yaw) * std::cos(pitch) };
    dai_render_camera(renderer_, eye, centre_, dai_vec3{ 0, 1, 0 }, FOV, radius_ * 0.02f, distance * 6);
    if (joints_) {
        std::vector<float> matrices((size_t)joints_ * 16);
        const uint32_t n = dai_model_pose(model_, shot.clip, shot.time, matrices.data(), joints_);
        dai_render_joints(renderer_, matrices.data(), n);
    }
    std::vector<dai_render_instance> list(MAX_INSTANCES);
    uint32_t n = dai_model_instances(model_, list.data(), MAX_INSTANCES - 1, dai_vec3{ 0, 0, 0 },
                                     dai_quat{ 0, 0, 0, 1 }, 1.0f);
    dai_render_instance ground{};
    ground.position = dai_vec3{ centre_.x, floor_, centre_.z };
    ground.rotation = dai_quat{ 0, 0, 0, 1 };
    ground.scale = dai_vec3{ radius_ * 5, 1, radius_ * 5 };
    ground.color = dai_vec3{ 0.11f, 0.11f, 0.09f };
    ground.mesh = DAI_MESH_PLANE;
    ground.roughness = 1;
    list[n++] = ground;
    dai_render_frame(renderer_, list.data(), n);
    rgba.resize((size_t)width() * height() * 4);
    return dai_render_readback(renderer_, rgba.data(), rgba.size()) == DAI_OK;
}

}  // namespace daiagent

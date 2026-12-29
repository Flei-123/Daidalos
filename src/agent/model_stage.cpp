#include "model_stage.hpp"

#include "dai_morph.h"

#include "studio.hpp"

#include <algorithm>
#include <cmath>

namespace daiagent {
namespace {

const float SHADOW_MARGIN = 1.6f;      // times the radius of what is in the picture
const float PI = 3.14159265f;
const float FOV = 32.0f;
const uint32_t MAX_INSTANCES = 64;

float radians(float degrees) { return degrees * PI / 180; }

}  // namespace

ModelStage::~ModelStage() {
    if (model_) dai_model_release(renderer_, model_);
    if (renderer_) dai_render_destroy(renderer_);
}

bool ModelStage::open(const std::string &glb, uint32_t width, uint32_t height, std::string *error) {
    renderer_ = open_studio(width, height, error);
    if (!renderer_) return false;
    char message[256] = { 0 };
    model_ = dai_gltf_load(renderer_, glb.c_str(), message, sizeof(message));
    if (!model_) {
        *error = message;
        return false;
    }
    joints_ = dai_model_get_info(model_).joints;
    light_studio(renderer_, 1);
    whole();
    return true;
}

void ModelStage::whole() {
    const dai_model_info info = dai_model_get_info(model_);
    const dai_vec3 lo = info.bounds_min, hi = info.bounds_max;
    centre_ = dai_vec3{ (lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2 };
    half_ = dai_vec3{ (hi.x - lo.x) / 2, (hi.y - lo.y) / 2, (hi.z - lo.z) / 2 };
    radius_ = std::sqrt(half_.x * half_.x + half_.y * half_.y + half_.z * half_.z);
    floor_ = std::min(0.0f, lo.y);
    dai_render_shadow_extent(renderer_, radius_ * SHADOW_MARGIN);
}

bool ModelStage::set_effects(const std::string &text, std::string *error) {
    return set_studio_effects(renderer_, text, error);
}

void ModelStage::focus(dai_vec3 centre, float radius) {
    centre_ = centre;
    radius_ = radius;
    half_ = dai_vec3{ 0, 0, 0 };
    dai_render_shadow_extent(renderer_, radius_ * SHADOW_MARGIN);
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

void ModelStage::pose(const StageShot &shot) {
    faced_ = daiface::has_face(model_);
    std::vector<float> matrices((size_t)joints_ * 16);
    if (faced_) {
        const daiface::Played played = daiface::play(model_, shot.clip, shot.time, shot.face, shot.time);
        dai_render_faces(renderer_, played.weights.data(), (uint32_t)played.weights.size());
        dai_model_pose_local(model_, played.trs.data(), (uint32_t)(played.trs.size() / 10), matrices.data(), joints_);
    } else if (joints_) {
        dai_model_pose(model_, shot.clip, shot.time, matrices.data(), joints_);
    }
    if (joints_) dai_render_joints(renderer_, matrices.data(), joints_);
}

bool ModelStage::draw(const StageShot &shot, std::vector<uint8_t> &rgba) {
    const float yaw = radians(shot.yaw), pitch = radians(shot.pitch);
    const float distance = framing_distance(yaw, pitch) * away_;
    const dai_vec3 target{ centre_.x + drift_.x, centre_.y, centre_.z + drift_.z };
    const dai_vec3 eye{ target.x + distance * std::sin(yaw) * std::cos(pitch),
                        target.y + distance * std::sin(pitch),
                        target.z + distance * std::cos(yaw) * std::cos(pitch) };
    dai_render_camera(renderer_, eye, target, dai_vec3{ 0, 1, 0 }, FOV, radius_ * 0.02f, distance * 6);
    pose(shot);
    std::vector<dai_render_instance> list(MAX_INSTANCES);
    uint32_t n = dai_model_instances(model_, list.data(), MAX_INSTANCES - 1, dai_vec3{ 0, 0, 0 },
                                     dai_quat{ 0, 0, 0, 1 }, 1.0f);
    for (uint32_t i = 0; i < n; ++i) list[i].face = faced_ ? 1 : 0;
    dai_render_instance ground{};
    ground.position = dai_vec3{ target.x, floor_, target.z };
    ground.rotation = dai_quat{ 0, 0, 0, 1 };
    ground.scale = dai_vec3{ radius_ * 5, 1, radius_ * 5 };
    ground.color = dai_vec3{ 0.11f, 0.11f, 0.09f };
    ground.mesh = DAI_MESH_PLANE;
    ground.roughness = 1;
    list[n++] = ground;
    dai_render_still(renderer_, list.data(), n);
    return read_studio(renderer_, rgba);
}

}  // namespace daiagent

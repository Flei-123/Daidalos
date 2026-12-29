#include "rig.hpp"

#include "dai_effects.h"
#include "staging.hpp"

#include <cmath>

namespace daifilm {
namespace {

const float PI = 3.14159265f;
const float SENSOR_HEIGHT_MM = DAI_SENSOR_HEIGHT * 1000;       // what "lens" refers to

const Binding *camera_value(const std::vector<Binding> &bindings, const char *name) {
    for (const Binding &b : bindings)
        if (b.kind == TargetKind::CAMERA && b.name == name) return &b;
    return nullptr;
}

struct Values {
    const std::vector<Binding> &bindings;
    double time;
    const NodePlace &place;

    bool number(const char *name, float *out) const {
        const Binding *b = camera_value(bindings, name);
        if (!b) return false;
        const std::vector<float> v = b->numbers(time, place);
        if (v.empty()) return false;
        *out = v[0];
        return true;
    }

    bool vector(const char *name, dai_vec3 *out) const {
        const Binding *b = camera_value(bindings, name);
        if (!b) return false;
        const std::vector<float> v = b->numbers(time, place);
        if (v.size() < 3) return false;
        *out = dai_vec3{ v[0], v[1], v[2] };
        return true;
    }
};

// A hand holding the camera: three slow waves per axis whose phases come from
// the seed, so a time always gives the same jolt.
dai_vec3 wobble(double time, float rate, uint32_t seed) {
    float out[3];
    for (uint32_t axis = 0; axis < 3; ++axis) {
        float sum = 0, weight = 1.0f, frequency = rate;
        for (uint32_t wave = 0; wave < 3; ++wave) {
            const uint32_t hash = (seed * 2654435761u + axis * 40503u + wave * 9973u) * 2246822519u;
            sum += weight * std::sin((float)(time * frequency * 2 * PI) + (float)(hash % 6283) / 1000.0f);
            weight *= 0.5f;
            frequency *= 2.17f;
        }
        out[axis] = sum / 1.75f;
    }
    return dai_vec3{ out[0], out[1], out[2] };
}

// Distances and "@Node" keys may be mixed, so each key is turned into metres.
float focus_metres(const Binding &binding, double time, const daigame::Camera &camera, const NodePlace &place) {
    if (!binding.track) {
        const std::vector<float> v = binding.numbers(time, place);
        return v.empty() ? 0.0f : v[0];
    }
    Track metres = *binding.track;
    for (Key &key : metres.keys) {
        std::vector<float> at;
        if (!key.value.follows_node || !key_numbers(key, place, &at)) continue;
        key.value = Value{};
        key.value.numbers = { metres_ahead(camera, { at[0], at[1], at[2] }) };
    }
    Binding copy = binding;
    copy.track = &metres;
    const std::vector<float> v = copy.numbers(time, place);
    return v.empty() ? 0.0f : v[0];
}

// cam.angle turns around cam.orbit (or the target) on a circle.
void orbit(const Values &values, daigame::Camera *camera) {
    dai_vec3 centre = camera->look;
    const bool named = values.vector("orbit", &centre);
    float angle = 0, radius = 5, height = 1;
    const bool turning = values.number("angle", &angle);
    if (!named && !turning) return;
    values.number("radius", &radius);
    values.number("height", &height);
    const float a = angle * PI / 180.0f;
    camera->eye = dai_vec3{ centre.x + radius * std::sin(a), centre.y + height, centre.z + radius * std::cos(a) };
    if (named && !camera_value(values.bindings, "target")) camera->look = centre;
}

// The move's own distances unless the shot says others.
void follow_move(const Values &values, const Follow &follow, float aspect, daigame::Camera *camera) {
    Move move = Move::CHASE;
    move_named(camera_word(values.bindings, "move", values.time), &move);
    FollowOffsets offsets = offsets_of(move);
    values.number("radius", &offsets.radius);
    values.number("angle", &offsets.angle);
    values.number("height", &offsets.height);
    values.number("lens", &offsets.lens);
    place_follow_camera(move, follow, offsets, camera);
    if (!follow.others.empty()) keep_in_picture(follow, aspect, camera);
}

dai_vec3 rotated(const dai_quat &q, const dai_vec3 &v) {
    const dai_vec3 t{ 2 * (q.y * v.z - q.z * v.y), 2 * (q.z * v.x - q.x * v.z), 2 * (q.x * v.y - q.y * v.x) };
    return { v.x + q.w * t.x + q.y * t.z - q.z * t.y, v.y + q.w * t.y + q.z * t.x - q.x * t.z,
             v.z + q.w * t.z + q.x * t.y - q.y * t.x };
}

// Degrees a tilting node turns the picture around the view axis.
float tilt_of(const dai_quat &q, const daigame::Camera &camera) {
    const dai_vec3 f{ camera.look.x - camera.eye.x, camera.look.y - camera.eye.y, camera.look.z - camera.eye.z };
    const dai_vec3 up = rotated(q, dai_vec3{ 0, 1, 0 });
    dai_vec3 right{ -f.z, 0, f.x };     // f x (0,1,0)
    const float flat = std::hypot(right.x, right.z), length = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
    if (flat < 1e-5f || length < 1e-5f) return 0;
    right.x /= flat;
    right.z /= flat;
    const dai_vec3 level{ (right.y * f.z - right.z * f.y) / length, (right.z * f.x - right.x * f.z) / length,
                          (right.x * f.y - right.y * f.x) / length };
    const float across = up.x * right.x + up.z * right.z;
    const float along = up.x * level.x + up.y * level.y + up.z * level.z;
    return std::atan2(across, along) * 180 / PI;
}

// cam.space: eye and target are places in that node's own frame, so the camera
// rides a boat or a lift with it.
void carry(const std::string &node_name, daigame::Camera *camera) {
    const dai_node node = dai_doc_find(daigame::document(), node_name.c_str());
    dai_vec3 position{};
    dai_quat q{ 0, 0, 0, 1 };
    if (!node || !daigame::shown_transform(node, &position, &q)) return;
    for (dai_vec3 *point : { &camera->eye, &camera->look }) {
        const dai_vec3 r = rotated(q, *point);
        *point = dai_vec3{ position.x + r.x, position.y + r.y, position.z + r.z };
    }
    camera->roll += tilt_of(q, *camera);
}

}  // namespace

std::string camera_word(const std::vector<Binding> &bindings, const char *name, double time) {
    const Binding *b = camera_value(bindings, name);
    return b ? b->word(time) : std::string();
}

float metres_ahead(const daigame::Camera &camera, dai_vec3 at) {
    const dai_vec3 view = { camera.look.x - camera.eye.x, camera.look.y - camera.eye.y, camera.look.z - camera.eye.z };
    const float length = std::sqrt(view.x * view.x + view.y * view.y + view.z * view.z);
    if (length <= 0) return 0;
    return ((at.x - camera.eye.x) * view.x + (at.y - camera.eye.y) * view.y + (at.z - camera.eye.z) * view.z) / length;
}

View film_view(const std::vector<Binding> &bindings, double time, const daigame::Camera &fallback,
               const NodePlace &place, const Follow *follow, float aspect) {
    const Values values{ bindings, time, place };
    View view;
    daigame::Camera &camera = view.camera;
    camera = fallback;
    values.vector("eye", &camera.eye);
    values.vector("target", &camera.look);
    if (!follow) orbit(values, &camera);
    float lens = 0, shake = 0, rate = 0.7f, seed = 1;
    if (!follow && values.number("lens", &lens) && lens > 0) camera.fov = 2 * std::atan(SENSOR_HEIGHT_MM / 2 / lens) * 180 / PI;
    if (follow) follow_move(values, *follow, aspect, &camera);
    values.number("fov", &camera.fov);
    values.number("roll", &camera.roll);
    values.number("shift", &camera.shift);
    values.number("near", &camera.near_plane);
    values.number("far", &camera.far_plane);
    values.number("shake_rate", &rate);
    values.number("seed", &seed);
    values.number("shake", &shake);
    if (follow) shake += follow->jolt;
    if (shake > 0) {
        const dai_vec3 a = wobble(time, rate, (uint32_t)seed), b = wobble(time, rate * 1.3f, (uint32_t)seed + 101);
        camera.eye = dai_vec3{ camera.eye.x + a.x * shake, camera.eye.y + a.y * shake, camera.eye.z + a.z * shake };
        camera.look = dai_vec3{ camera.look.x + b.x * shake * 1.5f, camera.look.y + b.y * shake * 1.5f,
                                camera.look.z + b.z * shake * 1.5f };
    }
    const std::string space = camera_word(bindings, "space", time);
    if (!space.empty()) carry(space, &camera);
    const Binding *focus = camera_value(bindings, "focus");
    view.focus_named = focus != nullptr;
    if (focus) view.focus = focus_metres(*focus, time, camera, place);
    return view;
}

}  // namespace daifilm

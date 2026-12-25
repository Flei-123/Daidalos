#include "rig.hpp"

#include <cmath>

namespace daifilm {
namespace {

const float PI = 3.14159265f;
const float SENSOR_HEIGHT_MM = 24.0f;   // of a full frame camera, what "lens" refers to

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

float distance(dai_vec3 a, dai_vec3 b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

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
float focus_metres(const Binding &binding, double time, dai_vec3 eye, const NodePlace &place) {
    if (!binding.track) {
        const std::vector<float> v = binding.numbers(time, place);
        return v.empty() ? 0.0f : v[0];
    }
    Track metres = *binding.track;
    for (Key &key : metres.keys) {
        std::vector<float> at;
        if (!key.value.follows_node || !key_numbers(key, place, &at)) continue;
        key.value = Value{};
        key.value.numbers = { distance(eye, dai_vec3{ at[0], at[1], at[2] }) };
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

}  // namespace

View film_view(const std::vector<Binding> &bindings, double time, const daigame::Camera &fallback,
               const NodePlace &place) {
    const Values values{ bindings, time, place };
    View view;
    daigame::Camera &camera = view.camera;
    camera = fallback;
    values.vector("eye", &camera.eye);
    values.vector("target", &camera.look);
    orbit(values, &camera);
    float lens = 0, shake = 0, rate = 0.7f, seed = 1;
    if (values.number("lens", &lens) && lens > 0) camera.fov = 2 * std::atan(SENSOR_HEIGHT_MM / 2 / lens) * 180 / PI;
    values.number("fov", &camera.fov);
    values.number("roll", &camera.roll);
    values.number("shift", &camera.shift);
    values.number("near", &camera.near_plane);
    values.number("far", &camera.far_plane);
    values.number("shake_rate", &rate);
    values.number("seed", &seed);
    if (values.number("shake", &shake) && shake > 0) {
        const dai_vec3 a = wobble(time, rate, (uint32_t)seed), b = wobble(time, rate * 1.3f, (uint32_t)seed + 101);
        camera.eye = dai_vec3{ camera.eye.x + a.x * shake, camera.eye.y + a.y * shake, camera.eye.z + a.z * shake };
        camera.look = dai_vec3{ camera.look.x + b.x * shake * 1.5f, camera.look.y + b.y * shake * 1.5f,
                                camera.look.z + b.z * shake * 1.5f };
    }
    if (const Binding *focus = camera_value(bindings, "focus"))
        view.focus = focus_metres(*focus, time, camera.eye, place);
    return view;
}

}  // namespace daifilm

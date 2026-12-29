#include "shake.hpp"

#include <cmath>

namespace daifilm {
namespace {

const float PI = 3.14159265f;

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

}  // namespace

void shake_camera(daigame::Camera *camera, double time, float metres, float rate, uint32_t seed) {
    if (metres <= 0) return;
    const dai_vec3 a = wobble(time, rate, seed), b = wobble(time, rate * 1.3f, seed + 101);
    camera->eye = dai_vec3{ camera->eye.x + a.x * metres, camera->eye.y + a.y * metres, camera->eye.z + a.z * metres };
    camera->look = dai_vec3{ camera->look.x + b.x * metres * 1.5f, camera->look.y + b.y * metres * 1.5f,
                             camera->look.z + b.z * metres * 1.5f };
}

}  // namespace daifilm

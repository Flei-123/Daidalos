#include "float.hpp"

#include "dai_vecmath.hpp"

#include <cmath>

namespace daifloat {
namespace {

void spring(float &value, float &rate, float goal, const Hull &hull, float dt) {
    rate += (hull.buoyancy * (goal - value) - hull.damping * rate) * dt;
    value += rate * dt;
}

}  // namespace

bool water_level(const Water &water, const Hull &hull, dai_vec3 position, dai_quat heading, Level *out) {
    const float x = hull.half_extent.x, z = hull.half_extent.z;
    const dai_vec3 corners[4] = { { x, 0, z }, { -x, 0, z }, { x, 0, -z }, { -x, 0, -z } };
    float h[4];
    for (int i = 0; i < 4; ++i) {
        const dai_vec3 at = daimath::rotate(heading, corners[i]);
        if (!water(position.x + at.x, position.z + at.z, &h[i])) return false;
    }
    out->height = (h[0] + h[1] + h[2] + h[3]) * 0.25f + hull.half_extent.y * (1 - 2 * hull.draft);
    out->pitch = std::atan2((h[2] + h[3] - h[0] - h[1]) * 0.5f, 2 * z);
    out->roll = std::atan2((h[0] + h[2] - h[1] - h[3]) * 0.5f, 2 * x);
    return true;
}

void advance(Floating &it, const Hull &hull, const Water &water, float dt, dai_quat *rotation) {
    Level level;
    if (water_level(water, hull, it.position, it.heading, &level)) {
        spring(it.position.y, it.rise, level.height, hull, dt);
        spring(it.pitch, it.pitch_rate, level.pitch, hull, dt);
        spring(it.roll, it.roll_rate, level.roll, hull, dt);
    }
    const dai_quat pitch{ std::sin(it.pitch * 0.5f), 0, 0, std::cos(it.pitch * 0.5f) };
    const dai_quat roll{ 0, 0, std::sin(it.roll * 0.5f), std::cos(it.roll * 0.5f) };
    *rotation = daimath::qmul(it.heading, daimath::qmul(pitch, roll));
}

}  // namespace daifloat

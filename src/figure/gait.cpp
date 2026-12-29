#include "gait.hpp"

namespace daifigure {
namespace {

const float TELEPORT_STRIDES = 3;   // further off than this it was not walking
const float PROBE_UP = 0.6f;        // the ground is asked about from above the limb's height

dai_vec3 on_ground(dai_vec3 p, float above, const Ground &ground) {
    float height = p.y;
    if (ground({ p.x, above + PROBE_UP, p.z }, &height)) p.y = height;
    return p;
}

dai_vec3 rest_place(const Step &limb, dai_vec3 position, float yaw) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    return { position.x + limb.home.x * c + limb.home.z * s, position.y + limb.home.y,
             position.z - limb.home.x * s + limb.home.z * c };
}

}  // namespace

void Gait::update(dai_vec3 position, float yaw, dai_vec3 velocity, float dt, const Ground &ground) {
    const float speed = std::hypot(velocity.x, velocity.z);
    // Faster bodies take quicker steps, or the limbs are left behind.
    const float duration = speed > 0 ? std::min(swing_time, stride / (speed * 1.5f)) : swing_time;
    for (Step &limb : limbs) {
        const dai_vec3 rest = rest_place(limb, position, yaw);
        // Turning on the spot alone moves a resting place by up to twice its reach.
        const float turned = 2 * std::hypot(limb.home.x, limb.home.z);
        if (!limb.set || length(sub(rest, limb.planted)) > stride * TELEPORT_STRIDES + turned) {
            limb.planted = limb.from = limb.to = on_ground(rest, rest.y, ground);
            limb.swing = 1;
            limb.set = true;
        }
        if (limb.swing >= 1) continue;
        limb.swing = std::min(1.0f, limb.swing + dt / duration);
        if (limb.swing >= 1) limb.planted = limb.to;
    }
    // At most one group in the air, the one that lags the most.
    for (const Step &limb : limbs)
        if (limb.swing < 1) return;
    int group = -1;
    // Half a stride behind while walking; standing still, feet settle under the body.
    float worst = speed > 0.1f ? stride * 0.5f : stride * 0.25f;
    for (const Step &limb : limbs) {
        const dai_vec3 rest = rest_place(limb, position, yaw);
        const float lag = std::hypot(rest.x - limb.planted.x, rest.z - limb.planted.z);
        if (lag > worst) { worst = lag; group = limb.group; }
    }
    for (Step &limb : limbs) {
        if (limb.group != group) continue;
        const dai_vec3 rest = rest_place(limb, position, yaw);
        dai_vec3 to = add(rest, scaled({ velocity.x, 0, velocity.z }, duration));
        limb.from = limb.planted;
        limb.to = on_ground(to, rest.y, ground);
        limb.swing = 0;
    }
}

void Gait::carry(dai_vec3 by) {
    for (Step &limb : limbs) {
        limb.planted = add(limb.planted, by);
        limb.from = add(limb.from, by);
        limb.to = add(limb.to, by);
    }
}

dai_vec3 Gait::foot(size_t i) const {
    const Step &limb = limbs[i];
    if (limb.swing >= 1) return limb.planted;
    const float t = limb.swing, rise = std::max(limb.from.y, limb.to.y);
    dai_vec3 p = add(limb.from, scaled(sub(limb.to, limb.from), t));
    // Over the edge of a step, not through it.
    const float arc = std::sin(3.14159265f * t);
    p.y += arc * (lift + std::max(0.0f, rise - p.y));
    return p;
}

}  // namespace daifigure

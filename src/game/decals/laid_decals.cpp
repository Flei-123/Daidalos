#include "decals.hpp"

#include "../game_state.hpp"

#include "dai_decals.h"
#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

dai_vec3 cross(dai_vec3 a, dai_vec3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

dai_vec3 unit(dai_vec3 v, dai_vec3 otherwise) {
    const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return length > 1e-6f ? dai_vec3{ v.x / length, v.y / length, v.z / length } : otherwise;
}

// The turn that takes the axes to these, which stand at right angles.
dai_quat turn_to(dai_vec3 x, dai_vec3 y, dai_vec3 z) {
    const float w2 = 1 + x.x + y.y + z.z, x2 = 1 + x.x - y.y - z.z, y2 = 1 - x.x + y.y - z.z, z2 = 1 - x.x - y.y + z.z;
    dai_quat q;
    // the largest first: the others are divided by it
    if (w2 >= std::max({ x2, y2, z2 })) q = { y.z - z.y, z.x - x.z, x.y - y.x, w2 };
    else if (x2 >= std::max(y2, z2)) q = { x2, x.y + y.x, z.x + x.z, y.z - z.y };
    else if (y2 >= z2) q = { x.y + y.x, y2, y.z + z.y, z.x - x.z };
    else q = { z.x + x.z, y.z + z.y, z2, x.y - y.x };
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return { q.x / length, q.y / length, q.z / length, q.w / length };
}

// Where the simulation has it, a body by its own frame: that is the one it is drawn by.
bool pose_now(dai_node node, dai_vec3 *position, dai_quat *rotation) {
    const State &g = state();
    dai_transform t{};
    const dai_body body = dai_scene_body(g.scene, dai_doc_sync_entity(g.sync, node));
    if (body == DAI_INVALID_BODY || dai_body_get(g.world, body, &t) != DAI_OK) return live_transform(node, position, rotation);
    *position = t.position;
    *rotation = t.rotation;
    return true;
}

double seconds_now() { return (double)run_tick() * tick_seconds(); }

}  // namespace

float decal_strength(const LaidDecal &d, double now) {
    if (d.life <= 0) return d.opacity;
    const double over = now - d.born - d.life;
    if (over <= 0) return d.opacity;
    return d.fade > 0 ? d.opacity * (float)std::max(1.0 - over / d.fade, 0.0) : 0.0f;
}

dai_quat decal_rotation(dai_vec3 normal, float turn) {
    const dai_vec3 out = unit(normal, { 0, 1, 0 });
    const dai_vec3 up = std::fabs(out.y) > 0.99f ? dai_vec3{ 0, 0, -1 } : dai_vec3{ 0, 1, 0 };
    const dai_vec3 right = unit(cross(up, out), { 1, 0, 0 });
    const dai_quat upright = turn_to(right, cross(out, right), out);
    return daimath::qmul(upright, { 0, 0, std::sin(turn / 2), std::cos(turn / 2) });
}

uint32_t lay_decal(LaidDecal d) {
    LaidDecals &laid = state().run.decals;
    dai_vec3 at{};
    dai_quat turned{ 0, 0, 0, 1 };
    if (d.on != DAI_INVALID_NODE && pose_now(d.on, &at, &turned)) {
        const dai_quat back = daimath::conjugate(turned);
        d.position = daimath::rotate(back, { d.position.x - at.x, d.position.y - at.y, d.position.z - at.z });
        d.rotation = daimath::qmul(back, d.rotation);
    } else {
        d.on = DAI_INVALID_NODE;
    }
    const double now = seconds_now();
    laid.all.erase(std::remove_if(laid.all.begin(), laid.all.end(), [now](const LaidDecal &old) { return decal_strength(old, now) <= 0; }),
                   laid.all.end());
    if (laid.all.size() >= DAI_MAX_DECALS) laid.all.erase(laid.all.begin());
    d.number = ++laid.last_number;
    d.born = now;
    laid.all.push_back(d);
    return d.number;
}

bool wipe_decal(uint32_t number, double seconds) {
    const double now = seconds_now();
    for (LaidDecal &d : state().run.decals.all) {
        if (d.number != number) continue;
        // from what is left of it, so that wiping one that fades already does not bring it back
        d.opacity = decal_strength(d, now);
        d.born = now - 1;
        d.life = 1;
        d.fade = std::max(seconds, 0.0);
        return true;
    }
    return false;
}

}  // namespace daigame

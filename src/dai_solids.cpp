// The shapes of a world as plain primitives (include/dai_query.h): what lets a caller
// find exact distances itself instead of probing the physics with rays.
#include "dai_query.h"
#include "dai_vecmath.hpp"
#include "dai_world.hpp"

#include <algorithm>
#include <cmath>

using namespace dai;
using namespace daiengine;

namespace {

float bound_of(int shape, dai_vec3 h) {
    if (shape == DAI_SHAPE_SPHERE) return h.x;
    if (shape == DAI_SHAPE_CAPSULE) return h.x + h.y;
    if (shape == DAI_SHAPE_CYLINDER) return std::sqrt(h.x * h.x + h.y * h.y);
    return std::sqrt(h.x * h.x + h.y * h.y + h.z * h.z);
}

struct Gather {
    dai_vec3 center;
    float reach;
    dai_solid *out;
    uint32_t count, max;

    void add(int shape, dai_vec3 half, dai_vec3 position, dai_quat rotation, dai_body body) {
        const dai_vec3 d = daimath::difference(position, center);
        const float far = reach + bound_of(shape, half);
        if (count >= max || daimath::dot(d, d) > far * far) return;
        out[count++] = { shape, half, position, rotation, body };
    }
};

void gather_body(const dai_world *w, uint32_t slot, Gather *g) {
    const BodySlot &s = w->slots[slot];
    dai_vec3 position{};
    dai_quat rotation{ 0, 0, 0, 1 };
    w->phys->get_transform(slot, position, rotation);
    const dai_body id = pack(slot, s.generation);
    if (s.desc.shape != DAI_SHAPE_COMPOUND) {
        g->add(s.desc.shape, s.desc.half_extent, position, rotation, id);
        return;
    }
    // A compound is simulated about its centre of mass; its parts are placed from the body origin.
    const dai_vec3 com = daimath::rotate(daimath::conjugate(s.desc.rotation),
                                         daimath::difference(s.spawn_pos, s.desc.position));
    const dai_vec3 origin = daimath::difference(position, daimath::rotate(rotation, com));
    for (const dai_compound_part &p : s.parts)
        g->add(p.shape, p.half_extent, daimath::sum(origin, daimath::rotate(rotation, p.offset)),
               daimath::qmul(rotation, p.rotation), id);
}

}  // namespace

bool daiengine::body_accepted(const dai_world *w, uint32_t slot, const dai_ray_filter &filter) {
    if (slot >= w->slots.size() || !w->slots[slot].alive) return false;
    const BodySlot &body = w->slots[slot];
    if (filter.skip_sensors && body.desc.sensor) return false;
    if (filter.skip_dynamic && body.desc.motion == DAI_DYNAMIC) return false;
    const dai_body id = pack(slot, body.generation);
    return std::find(filter.ignore, filter.ignore + filter.ignore_count, id) == filter.ignore + filter.ignore_count;
}

uint32_t dai_solids_near(dai_world *w, dai_vec3 center, float reach, const dai_ray_filter *filter,
                         dai_solid *out, uint32_t max) {
    if (!w || !out) return 0;
    Gather g{ center, reach, out, 0, max };
    const dai_ray_filter all{};
    for (uint32_t i = 0; i < w->slot_end; ++i)
        if (body_accepted(w, i, filter ? *filter : all)) gather_body(w, i, &g);
    return g.count;
}

int dai_terrain_height(dai_world *w, float x, float z, float *height) {
    if (!w || !height || w->terrain_heights.empty()) return 0;
    const dai_terrain_shape &t = w->terrain;
    const float cx = (x - t.origin.x) / t.spacing, cz = (z - t.origin.z) / t.spacing;
    const float last = (float)(t.samples - 1);
    if (cx < 0 || cz < 0 || cx > last || cz > last) return 0;
    const uint32_t col = std::min((uint32_t)cx, t.samples - 2), row = std::min((uint32_t)cz, t.samples - 2);
    const float fx = cx - col, fz = cz - row;
    const float *h = w->terrain_heights.data() + (size_t)row * t.samples + col;
    const float a = h[0], b = h[1], c = h[t.samples], d = h[t.samples + 1];
    // The quad is split from (1,0) to (0,1), as the collision shape does.
    *height = t.origin.y + (fx + fz < 1 ? a + (b - a) * fx + (c - a) * fz
                                        : d + (c - d) * (1 - fx) + (b - d) * (1 - fz));
    return 1;
}

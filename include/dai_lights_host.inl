/* dai_lights_host.inl - the Light component, collected out of the document.
 *
 * The scene layer carries meshes and bodies; it does not carry lights. So a
 * host walks the document once per frame and hands the renderer the list -
 * which is also what keeps a lamp editable WHILE the game plays, because
 * nothing is cached anywhere in between.
 *
 * One implementation for every host: a lamp that lights in one and not in the
 * other is the bug this file exists to prevent. Callers: src/game/ (shipped
 * game and agent tool) and tools/modeling_shot.cpp.
 *
 *   #include "dai_lights_host.inl"
 *   dai_lights_host_collect(doc, renderer, live, user);  // once per frame
 *
 * `live` may be null: then the document's own transforms are used. It returns
 * non zero when it knows better (a simulated body, a lamp being dragged).
 * `candidates` may be null (scan the whole document); a host with a large
 * static scene passes the nodes it already knows to carry a light.
 */
#ifndef DAI_LIGHTS_HOST_INL
#define DAI_LIGHTS_HOST_INL

#include "dai_doc.h"
#include "dai_render.h"
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

typedef int (*dai_lights_live_fn)(void *user, dai_node node, dai_vec3 *pos, dai_quat *rot);

/* A fire shines from the middle of its flames, not from the ground it burns on: share of
 * their size. */
static const float DAI_FLAME_MIDDLE = 0.6f;

/* A directional light is the sun, not an entry in the list. */
struct dai_host_sun {
    dai_vec3 to_sun{ 0, 1, 0 }, color{ 1, 1, 1 };
    float    intensity = 0;
    bool     found = false;
};

/* The way a light node faces, its -Z: where a spot shines and where the sun stands. */
static inline dai_vec3 dai_lights_host_facing(dai_quat q) {
    return { -2 * (q.x * q.z + q.w * q.y), -2 * (q.y * q.z - q.w * q.x), 2 * (q.x * q.x + q.y * q.y) - 1 };
}

/* The way the width of an area lamp runs, its +X. */
static inline dai_vec3 dai_lights_host_right(dai_quat q) {
    return { 1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y + q.w * q.z), 2 * (q.x * q.z - q.w * q.y) };
}

/* 0..1 without a step in it: a number per whole `at`, joined up. */
static inline float dai_lights_host_noise(uint32_t seed, double at) {
    const double whole = std::floor(at);
    const auto number = [seed](int64_t i) {
        uint32_t x = seed * 374761393u + (uint32_t)i * 2654435761u;
        x = (x ^ (x >> 13)) * 1274126177u;
        return (float)((x ^ (x >> 16)) & 0xFFFF) / 65535.0f;
    };
    const float part = (float)(at - whole), s = part * part * (3 - 2 * part);
    return number((int64_t)whole) * (1 - s) + number((int64_t)whole + 1) * s;
}

/* A fire breathes slowly, flutters a few times a second, and now and then ducks. Its
 * middle moves with the flames, which is what makes the shadows around it dance; what
 * is left of a low fire is redder. A point lamp that throws shadows stays where it is: six
 * maps that are drawn once cost nothing, drawn for every picture they do. */
static inline void dai_lights_host_burn(float flicker, uint32_t node, double seconds, dai_light *L) {
    const float breath = dai_lights_host_noise(node, seconds * 1.7), flutter = dai_lights_host_noise(node + 101, seconds * 7.3),
                shiver = dai_lights_host_noise(node + 202, seconds * 15.1);
    const float low = flicker * (0.50f * breath * breath + 0.35f * flutter + 0.15f * shiver);
    const float sway = L->type == DAI_LIGHT_POINT && L->shadow ? 0 : flicker * 0.02f * L->range;
    L->intensity *= 1.0f - low;
    L->color.y *= 1.0f - 0.25f * low;
    L->color.z *= 1.0f - 0.45f * low;
    L->position.x += sway * (dai_lights_host_noise(node + 303, seconds * 4.1) - 0.5f);
    L->position.y += sway * (dai_lights_host_noise(node + 404, seconds * 5.3) - 0.5f);
    L->position.z += sway * (dai_lights_host_noise(node + 505, seconds * 4.7) - 0.5f);
}

/* What a light node says, with every "0 = default" filled in. */
static inline dai_light dai_lights_host_light(const dai_node_desc &r, dai_vec3 position, dai_quat rotation) {
    const dai_vec3 &c = r.light_color;
    const float cone = r.light_cone > 0.0f ? r.light_cone : 30.0f;
    dai_light L{};
    L.position = position;
    L.color = (c.x || c.y || c.z) ? c : dai_vec3{ 1, 1, 1 };
    L.intensity = r.light_intensity > 0.0f ? r.light_intensity : 1.0f;
    L.range = r.light_range > 0.0f ? r.light_range : 10.0f;
    L.direction = dai_lights_host_facing(rotation);
    L.type = r.light == 2 ? DAI_LIGHT_SPOT : r.light == 4 ? DAI_LIGHT_AREA : DAI_LIGHT_POINT;
    L.inner_deg = r.light == 2 ? cone * 0.7f : 0.0f;
    L.outer_deg = r.light == 2 ? cone : 0.0f;
    L.baked = r.light_bake != 0;
    L.shadow = r.light_shadow != 0;
    L.pattern = r.light_pattern > 1.0f ? 1.0f : r.light_pattern > 0.0f ? r.light_pattern : 0.0f;
    if (L.type == DAI_LIGHT_AREA) {
        L.right = dai_lights_host_right(rotation);
        L.width = r.light_width > 0.0f ? r.light_width : 1.0f;
        L.height = r.light_height > 0.0f ? r.light_height : 1.0f;
        L.unmirrored = r.light_unmirrored != 0;
    }
    return L;
}

/* The group a lamp or glowing thing is baked and dimmed with: what it says, else
 * the branch of the power grid that feeds it (docs/POWER.md). Empty = none. */
static inline std::string dai_light_group_of(const dai_doc *doc, dai_node node) {
    dai_node_desc r{};
    for (dai_node at = node; at && dai_doc_get(doc, at, &r) == DAI_OK; at = r.parent) {
        if (at == node && r.light_group[0]) return r.light_group;
        // What hangs below a consumer shares it. Emergency lamps burn exactly when
        // their feed does not, so their echo needs a factor of its own.
        if (r.power_from[0])
            return std::string(r.power_from) + (r.power_emergency > 0 ? " emergency" : "");
    }
    return {};
}

/* The lights as plain data. Appends nothing for the sun, that goes to `sun`. `moment`,
 * in seconds, is what burning ones are read at; null leaves them steady. */
static inline void dai_lights_host_read(dai_doc *doc, dai_lights_live_fn live, void *user,
                                 const std::vector<dai_node> *candidates,
                                 std::vector<dai_light> *lights, dai_host_sun *sun,
                                 const double *moment = nullptr, std::vector<dai_node> *owners = nullptr) {
    static std::vector<dai_node> ids;
    if (candidates) {
        ids = *candidates;
    } else {
        ids.resize(dai_doc_count(doc));
        if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    }
    for (dai_node id : ids) {
        const dai_node_desc *record = dai_doc_peek(doc, id);
        if (!record || !record->light) continue;
        const dai_node_desc &lr = *record;
        dai_vec3 wp{}, ws{ 1, 1, 1 };
        dai_quat wr{ 0, 0, 0, 1 };
        dai_doc_world_transform(doc, id, &wp, &wr, &ws);
        if (live) live(user, id, &wp, &wr);
        if (lr.emitter) wp.y += lr.emitter_size_start * DAI_FLAME_MIDDLE;
        dai_light light = dai_lights_host_light(lr, wp, wr);
        if (moment && lr.light_flicker > 0) dai_lights_host_burn(lr.light_flicker, id, *moment, &light);
        if (lr.light != 3) {
            lights->push_back(light);
            if (owners) owners->push_back(id);      // which node each entry of `lights` is
            continue;
        }
        sun->to_sun = dai_lights_host_facing(wr);
        sun->color = light.color;
        sun->intensity = light.intensity;
        sun->found = true;
    }
}

static inline void dai_lights_host_collect(dai_doc *doc, dai_renderer *r, dai_lights_live_fn live,
                                           void *user, const std::vector<dai_node> *candidates = nullptr) {
    if (!doc || !r) return;
    static std::vector<dai_light> lights;
    lights.clear();
    dai_host_sun sun;
    dai_lights_host_read(doc, live, user, candidates, &lights, &sun);
    if (sun.found) dai_render_sun(r, sun.to_sun, sun.color, sun.intensity);
    dai_render_lights(r, lights.empty() ? nullptr : lights.data(), (uint32_t)lights.size());
}

#endif /* DAI_LIGHTS_HOST_INL */

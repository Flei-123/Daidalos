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
#include <vector>

typedef int (*dai_lights_live_fn)(void *user, dai_node node, dai_vec3 *pos, dai_quat *rot);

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
    if (L.type == DAI_LIGHT_AREA) {
        L.right = dai_lights_host_right(rotation);
        L.width = r.light_width > 0.0f ? r.light_width : 1.0f;
        L.height = r.light_height > 0.0f ? r.light_height : 1.0f;
        L.unmirrored = r.light_unmirrored != 0;
    }
    return L;
}

/* The lights as plain data. Appends nothing for the sun, that goes to `sun`. */
static inline void dai_lights_host_read(dai_doc *doc, dai_lights_live_fn live, void *user,
                                 const std::vector<dai_node> *candidates,
                                 std::vector<dai_light> *lights, dai_host_sun *sun) {
    static std::vector<dai_node> ids;
    if (candidates) {
        ids = *candidates;
    } else {
        ids.resize(dai_doc_count(doc));
        if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    }
    for (dai_node id : ids) {
        dai_node_desc lr{};
        if (dai_doc_get(doc, id, &lr) != DAI_OK || !lr.light) continue;
        dai_vec3 wp{}, ws{ 1, 1, 1 };
        dai_quat wr{ 0, 0, 0, 1 };
        dai_doc_world_transform(doc, id, &wp, &wr, &ws);
        if (live) live(user, id, &wp, &wr);
        const dai_light light = dai_lights_host_light(lr, wp, wr);
        if (lr.light != 3) {
            lights->push_back(light);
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

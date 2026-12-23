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

static void dai_lights_host_collect(dai_doc *doc, dai_renderer *r, dai_lights_live_fn live,
                                    void *user, const std::vector<dai_node> *candidates = nullptr) {
    if (!doc || !r) return;
    static std::vector<dai_light> lights;
    static std::vector<dai_node> ids;
    lights.clear();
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
        dai_vec3 col = (lr.light_color.x || lr.light_color.y || lr.light_color.z)
                     ? lr.light_color : dai_vec3{ 1, 1, 1 };
        float power = lr.light_intensity > 0.0f ? lr.light_intensity : 1.0f;
        float range = lr.light_range > 0.0f ? lr.light_range : 10.0f;
        /* A directional light is the sun, not an entry in the list. */
        if (lr.light == 3) {
            float x = wr.x, y = wr.y, z = wr.z, w = wr.w;
            dai_vec3 d{ 2*(x*z + w*y), 2*(y*z - w*x), 1 - 2*(x*x + y*y) };
            dai_render_sun(r, dai_vec3{ -d.x, -d.y, -d.z }, col, power);
            continue;
        }
        dai_light L{};
        L.position = wp; L.color = col; L.intensity = power; L.range = range;
        if (lr.light == 2) {
            float x = wr.x, y = wr.y, z = wr.z, w = wr.w;
            L.direction = { 2*(x*z + w*y), 2*(y*z - w*x), 1 - 2*(x*x + y*y) };
            L.direction = { -L.direction.x, -L.direction.y, -L.direction.z };
            L.type = DAI_LIGHT_SPOT;
            float cone = lr.light_cone > 0.0f ? lr.light_cone : 30.0f;
            L.inner_deg = cone * 0.7f;
            L.outer_deg = cone;
        } else {
            L.type = DAI_LIGHT_POINT;
        }
        lights.push_back(L);
    }
    dai_render_lights(r, lights.empty() ? nullptr : lights.data(), (uint32_t)lights.size());
}

#endif /* DAI_LIGHTS_HOST_INL */

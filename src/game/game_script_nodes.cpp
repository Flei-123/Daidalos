// scene.find / node.* for behaviours: the shipped half of the node host.
#include "game_state.hpp"
#include "dai_prelude.h"

#include <cstring>

#define DAI_PROPS_DOC daigame::state().doc
#include "dai_props_host.inl"
#include "dai_spawn_host.inl"

namespace daigame {
namespace {

static double sh_find(const char *name, void *) {
    if (!name || !*name || !state().doc) return -1.0;
    uint32_t n = dai_doc_count(state().doc);
    std::vector<dai_node> all(n);
    if (n) dai_doc_nodes(state().doc, all.data(), n);
    for (size_t i = 0; i < all.size(); ++i) {
        dai_node_desc r{};
        if (dai_doc_get(state().doc, all[i], &r) == DAI_OK && std::strcmp(r.name, name) == 0)
            return (double)(uint32_t)all[i];
    }
    return -1.0;
}
static int sh_get_pos(double id, double *xyz, void *) {
    dai_vec3 p{};
    if (!daigame::live_transform((dai_node)(uint32_t)id, &p, nullptr)) return 0;
    xyz[0] = p.x; xyz[1] = p.y; xyz[2] = p.z;
    return 1;
}
static void sh_set_pos(double id, const double *xyz, void *) {
    dai_vec3 p{ (float)xyz[0], (float)xyz[1], (float)xyz[2] };
    daigame::live_set_transform((dai_node)(uint32_t)id, &p, nullptr);
}
static int sh_get_rot(double id, double *xyzw, void *) {
    dai_quat q{};
    if (!daigame::live_transform((dai_node)(uint32_t)id, nullptr, &q)) return 0;
    xyzw[0] = q.x; xyzw[1] = q.y; xyzw[2] = q.z; xyzw[3] = q.w;
    return 1;
}
static void sh_set_rot(double id, const double *xyzw, void *) {
    dai_quat q{ (float)xyzw[0], (float)xyzw[1], (float)xyzw[2], (float)xyzw[3] };
    daigame::live_set_transform((dai_node)(uint32_t)id, nullptr, &q);
}
// The node's Text component. The document is the truth for it: nothing
// simulates a label, and draw_hud reads the document.
static void sh_set_text(double id, const char *str, void *) {
    dai_node_desc r{};
    if (!state().doc || dai_doc_get(state().doc, (dai_node)(uint32_t)id, &r) != DAI_OK) return;
    std::snprintf(r.text, sizeof(r.text), "%s", str ? str : "");
    if (!r.text_on) r.text_on = 1;
    dai_doc_set(state().doc, (dai_node)(uint32_t)id, &r);
}

static double sh_get_num(double id, const char *prop, void *) {
    return comp_get_num((dai_node)(uint32_t)id, prop, 0.0);
}
static void sh_set_num(double id, const char *prop, double v, void *) {
    comp_set_num((dai_node)(uint32_t)id, prop, v);
}
static int sh_get_vec(double id, const char *prop, double *xyz, void *) {
    return comp_get_vec((dai_node)(uint32_t)id, prop, xyz);
}
static void sh_set_vec(double id, const char *prop, const double *xyz, void *) {
    comp_set_vec((dai_node)(uint32_t)id, prop, xyz);
}
static const char *sh_get_str(double id, const char *prop, void *) {
    return comp_get_str((dai_node)(uint32_t)id, prop);
}
static void sh_set_str(double id, const char *prop, const char *v, void *) {
    comp_set_str((dai_node)(uint32_t)id, prop, v);
}


static double sh_spawn(double src, double parent, const char *name, void *) {
    return comp_spawn((dai_node)(uint32_t)src, (dai_node)(uint32_t)parent, name);
}
static int sh_destroy(double id, void *) {
    return comp_destroy((dai_node)(uint32_t)id);
}
static double sh_child_count(double id, void *) {
    return comp_child_count((dai_node)(uint32_t)id);
}
static double sh_child_at(double id, double index, void *) {
    return comp_child_at((dai_node)(uint32_t)id, index);
}
static double sh_parent_of(double id, void *) {
    return comp_parent_of((dai_node)(uint32_t)id);
}

static dai_script_node_host g_node_host = { sh_find, sh_get_pos, sh_set_pos,
                                            sh_get_rot, sh_set_rot, sh_set_text,
                                            sh_get_num, sh_set_num,
                                            sh_get_vec, sh_set_vec,
                                            sh_get_str, sh_set_str,
                                            sh_spawn, sh_destroy,
                                            sh_child_count, sh_child_at, sh_parent_of,
                                            nullptr };

}  // namespace

const dai_script_node_host *node_host() { return &g_node_host; }

}  // namespace daigame

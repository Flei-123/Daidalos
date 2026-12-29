// Has the renderer take the pictures that smooth surfaces reflect, once per
// scene (docs/LIGHTING.md): one for every node with a reflection.box.
#include "game_state.hpp"

#include "dai_reflection_probes.h"

namespace daigame {
namespace {

std::vector<dai_reflection_probe> find_probes(const std::vector<dai_node> &nodes) {
    std::vector<dai_reflection_probe> out;
    for (dai_node n : nodes) {
        dai_node_desc r{};
        if (dai_doc_get(state().doc, n, &r) != DAI_OK || r.reflection_box.x <= 0) continue;
        dai_reflection_probe p{ r.position, r.rotation, r.reflection_box };
        live_transform(n, &p.center, &p.rotation);
        out.push_back(p);
    }
    return out;
}

// What is carried by something that moves moves as well; a glow comes and goes.
bool stays_in_place(dai_node node) {
    dai_node_desc shown{};
    if (dai_doc_get(state().doc, node, &shown) == DAI_OK && shown.glow) return false;
    while (node) {
        dai_node_desc r{};
        if (dai_doc_get(state().doc, node, &r) != DAI_OK) break;
        if (!stands_still(r)) return false;
        node = r.parent;
    }
    return true;
}

// A door in the picture would stay there after it has been opened.
std::vector<dai_entity> hide_what_moves(const std::vector<dai_node> &nodes) {
    std::vector<dai_entity> hidden;
    for (dai_node n : nodes) {
        if (stays_in_place(n)) continue;
        dai_render_instance any;
        const dai_entity e = dai_doc_sync_entity(state().sync, n);
        if (!e || !dai_scene_entity_instances(state().scene, e, &any, 1)) continue;
        dai_scene_set_visible(state().scene, e, 0);
        hidden.push_back(e);
    }
    return hidden;
}

}  // namespace

bool stands_still(const dai_node_desc &node) {
    const bool driven = !node.no_body && !node.no_rigidbody && node.motion != DAI_STATIC;
    return !driven && !node.script[0];
}

namespace {

// Everything that stands still, as the pictures are to show it.
uint32_t standing_instances(const std::vector<dai_node> &nodes, std::vector<dai_render_instance> *out) {
    State &g = state();
    out->resize(g.instances.size());
    const std::vector<dai_entity> hidden = hide_what_moves(nodes);
    const uint32_t n = dai_scene_instances(g.scene, out->data(), (uint32_t)out->size(), 1.0f);
    for (dai_entity e : hidden) dai_scene_set_visible(g.scene, e, 1);
    return n;
}

void report(dai_result result) {
    if (result != DAI_OK) log("reflections: %s", dai_render_last_error(state().renderer));
}

void take_boxes(bool fresh) {
    State &g = state();
    g.reflections.scene = g.scene_path;
    g.reflections.boxes_changed = false;
    const std::vector<dai_node> nodes = all_nodes(g.doc);
    std::vector<dai_reflection_probe> probes = find_probes(nodes);
    if (probes.size() > DAI_MAX_REFLECTION_PROBES) {
        log("reflections: %zu boxes, only the first %d count", probes.size(), DAI_MAX_REFLECTION_PROBES);
        probes.resize(DAI_MAX_REFLECTION_PROBES);
    }
    std::vector<dai_render_instance> standing;
    const uint32_t n = standing_instances(nodes, &standing);
    const auto take = fresh ? dai_render_reflection_probes : dai_render_reflection_probes_update;
    report(take(g.renderer, probes.data(), (uint32_t)probes.size(), standing.data(), n));
}

void continue_taking() {
    std::vector<dai_render_instance> standing;
    const uint32_t n = standing_instances(all_nodes(state().doc), &standing);
    report(dai_render_reflection_probes_step(state().renderer, standing.data(), n));
}

}  // namespace

void apply_reflections(bool still) {
    State &g = state();
    const bool fresh = g.reflections.scene != g.scene_path;
    // a part's light is merged and then goes to the GPU: its probes wait until that is done
    if (!fresh && (g.baked.merging.valid() || g.baked.just_put_on)) return;
    if (fresh || g.reflections.boxes_changed) take_boxes(fresh);
    else if (dai_render_reflection_probes_pending(g.renderer)) continue_taking();
    // a still picture is complete at once, so that a jump in a film shows what playing shows
    while (still && dai_render_reflection_probes_pending(g.renderer)) continue_taking();
}

void release_reflections() {
    State &g = state();
    if (g.renderer) dai_render_reflection_probes(g.renderer, nullptr, 0, nullptr, 0);
    g.reflections = Reflections();
}

}  // namespace daigame

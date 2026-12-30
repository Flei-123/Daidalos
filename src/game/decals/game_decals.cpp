// Decals of a picture: nodes of the document and what behaviours laid, both on what they
// stick to as it is drawn, not as it is simulated: a moving thing would slide under them.
#include "decals.hpp"

#include "../game_state.hpp"

#include "dai_decals.h"
#include "dai_vecmath.hpp"

#include <map>

namespace daigame {
namespace {

class Collector {
public:
    void add(const std::string &material, dai_node on, dai_decal d) {
        d.material = material_of(material);
        if (!d.material || d.opacity <= 0) return;
        dai_vec3 at{};
        dai_quat turned{ 0, 0, 0, 1 };
        const State &g = state();
        if (on != DAI_INVALID_NODE) {
            if (dai_scene_drawn_pose(g.scene, dai_doc_sync_entity(g.sync, on), &at, &turned, &d.group) != DAI_OK) return;
            const dai_vec3 away = daimath::rotate(turned, d.position);
            d.position = { at.x + away.x, at.y + away.y, at.z + away.z };
            d.rotation = daimath::qmul(turned, d.rotation);
        }
        found_.push_back(d);
    }
    const std::vector<dai_decal> &found() const { return found_; }

private:
    // Asking for a material looks at its files, so once per picture has to do.
    dai_material material_of(const std::string &name) {
        const auto known = materials_.find(name);
        return known != materials_.end() ? known->second : materials_[name] = project_material(name);
    }
    std::map<std::string, dai_material> materials_;
    std::vector<dai_decal> found_;
};

void add_node(dai_node node, Collector *all) {
    const dai_node_desc *record = dai_doc_peek(state().doc, node);
    if (!record || !record->decal || record->disabled) return;
    const dai_node_desc &r = *record;
    const std::string stack = r.materials;
    dai_decal d{};
    d.rotation = { 0, 0, 0, 1 };
    d.half_extent = { r.decal_size.x * 0.5f, r.decal_size.y * 0.5f, r.decal_size.z * 0.5f };
    d.color = r.decal_color;
    d.opacity = r.decal_opacity;
    all->add(stack.substr(0, stack.find(';')), node, d);
}

}  // namespace

void apply_decals(const std::vector<dai_node> &nodes, float alpha) {
    const State &g = state();
    Collector all;
    for (dai_node node : nodes) add_node(node, &all);
    const double now = (double)run_tick() * tick_seconds() + since_tick(alpha);
    for (const LaidDecal &laid : g.run.decals.all)
        all.add(laid.material, laid.on, { laid.position, laid.rotation, laid.half_extent, 0, laid.color, decal_strength(laid, now), 0 });
    dai_render_decals(g.renderer, all.found().data(), (uint32_t)all.found().size());
}

}  // namespace daigame

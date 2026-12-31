#include "gather.hpp"

#include "placement.hpp"
#include "writing.hpp"

#include "../../game/hitbox_file.hpp"
#include "game.hpp"

#include "dai_doc.h"
#include "dai_nav.h"

#include <cmath>
#include <map>

namespace daicheck {

using daiblock::v3;

namespace {

// A model split and read once, however often it stands in the scene.
struct Model {
    ModelFile file;
    std::vector<std::unique_ptr<Solid>> solids;      // still parts only, model space
    std::vector<Writing> writing;
};

class Gatherer {
public:
    Gatherer(const std::string &project, World *out) : project_(project), out_(out) {}

    void node(dai_node id) {
        dai_node_desc r{};
        const dai_doc *doc = daigame::document();
        if (dai_doc_get(doc, id, &r) != DAI_OK || r.disabled || dai_node_is_land(&r)) return;
        Placement at = placement_of(id);
        Thing thing;
        thing.name = r.name;
        thing.asset = r.asset;
        if (!r.hidden) see(id, r, at, &thing);
        if (!r.no_body && !r.no_collider && !r.trigger) collide(r, at, &thing);
        if (thing.solids.empty() && thing.limbs.empty()) return;
        for (const auto &s : thing.solids) thing.bounds.take(s->bounds());
        for (const Limb &limb : thing.limbs)
            for (const V3 &p : limb.points) thing.bounds.take(p);
        out_->things.push_back(std::move(thing));
    }

private:
    Model *model(const std::string &asset) {
        const auto found = models_.find(asset);
        if (found != models_.end()) return found->second.get();
        std::unique_ptr<Model> m(new Model);
        if (!read_model(project_ + "/assets/" + asset, &m->file)) {
            out_->notes.push_back("cannot read assets/" + asset);
            m.reset();
        } else if (m->file.joint_names.empty()) {
            std::vector<daimodel::NamedMesh> parts;
            for (const ModelPart &p : m->file.parts) parts.push_back({ p.material, p.mesh });
            m->solids = solids_of(parts);
            m->writing = find_writing(m->solids);
        }
        return (models_[asset] = std::move(m)).get();
    }

    void see(dai_node id, const dai_node_desc &r, const Placement &at, Thing *thing) {
        if (!r.asset[0]) { see_shape(r, at, thing); return; }
        const Model *m = model(r.asset);
        if (!m) return;
        if (!m->file.joint_names.empty()) { thing->limbs = posed_limbs(id, m->file, at); return; }
        for (const auto &s : m->solids)
            thing->solids.emplace_back(new Solid(at.applied(s->mesh()), s->material()));
        for (const Writing &w : m->writing) thing->writing.push_back(at.applied(w));
    }

    // Plain visible shapes: walls, floors and posts built without a model.
    void see_shape(const dai_node_desc &r, const Placement &at, Thing *thing) {
        const bool special = r.blockout || r.water || r.sky || r.storm || r.scatter || r.lights || r.swarm ||
                             r.slime || r.dirt || r.decal;
        if (special || (r.no_body && !r.materials[0])) return;
        TriMesh mesh = shape_mesh(r.shape, r.half_extent);
        thing->solids.emplace_back(new Solid(at.applied(mesh), r.materials));
        if (r.shape != DAI_SHAPE_BOX) return;
        thing->materials = r.materials;
        thing->box = { 2 * r.half_extent.x * std::fabs(at.scale.x), 2 * r.half_extent.y * std::fabs(at.scale.y),
                       2 * r.half_extent.z * std::fabs(at.scale.z) };
    }

    void collide(const dai_node_desc &r, const Placement &at, Thing *thing) {
        std::vector<dai_compound_part> parts;
        if (r.shape == DAI_SHAPE_BOX) parts = daigame::asset_hitbox(r.asset);
        if (parts.empty()) {
            dai_compound_part own{};
            own.shape = r.blockout ? DAI_SHAPE_BOX : r.shape;
            own.half_extent = r.blockout ? dai_vec3{ r.blockout_size.x * 0.5f, r.blockout_size.y * 0.5f,
                                                     r.blockout_size.z * 0.5f }
                                         : r.half_extent;
            own.rotation = { 0, 0, 0, 1 };
            parts.push_back(own);
        }
        for (const dai_compound_part &p : parts) {
            const Collider c = at.collider(p, r.collider_center);
            out_->colliders.push_back(c);
            take_box(c, &thing->body_bounds);
        }
        thing->has_body = true;
    }

    static void take_box(const Collider &c, Bounds *out) {
        const Placement turned{ c.centre, c.rotation, { 1, 1, 1 } };
        for (int i = 0; i < 8; ++i)
            out->take(turned.applied(v3(i & 1 ? c.half.x : -c.half.x, i & 2 ? c.half.y : -c.half.y,
                                        i & 4 ? c.half.z : -c.half.z)));
    }

    std::string project_;
    World *out_;
    std::map<std::string, std::unique_ptr<Model>> models_;
};

std::vector<V3> walkable_points() {
    dai_nav *nav = daigame::navigation();
    std::vector<V3> out;
    if (!nav) return out;
    std::vector<dai_vec3> points(dai_nav_points(nav, nullptr, nullptr, 0));
    if (points.empty()) return out;
    points.resize(dai_nav_points(nav, points.data(), nullptr, (uint32_t)points.size()));
    for (const dai_vec3 &p : points) out.push_back(v3(p.x, p.y, p.z));
    return out;
}

}  // namespace

void gather_world(const std::string &project, World *out) {
    const dai_doc *doc = daigame::document();
    std::vector<dai_node> ids(dai_doc_count(doc));
    if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    out->project = project;
    Gatherer gatherer(project, out);
    for (dai_node id : ids) gatherer.node(id);
    out->walkable = walkable_points();
    if (out->walkable.empty()) out->notes.push_back("no walkable ground: missing collision was not checked");
}

}  // namespace daicheck

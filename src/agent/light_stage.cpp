#include "light_stage.hpp"

#include "game.hpp"
#include "light/bake/shape.hpp"

#include "dai_baked_light.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace daiagent {
namespace {

using dailight::BakeObject;
using dailight::BakeScene;
using dailight::BakeShape;
using dailight::Rgb;

const uint32_t MAX_PIECES = 256;
// Leaves and lattice take a light map nobody could see and a long bake.
const size_t FINELY_BUILT = 20000;
// A cutout with less left than this lets more light through than it stops.
const float MOSTLY_HOLES = 0.5f;

Rgb rgb(const dai_vec3 &c, float k = 1.0f) { return Rgb{ c.x * k, c.y * k, c.z * k }; }
dailight::V3 vector(const dai_vec3 &v) { return dailight::v3(v.x, v.y, v.z); }

// The answer of a node goes for everything below it as well: a lamp on a door
// swings with the door.
int bake_mode(const dai_doc *doc, dai_node node) {
    int mode = DAI_BAKE_AUTO;
    for (dai_node at = node; at;) {
        dai_node_desc r{};
        if (dai_doc_get(doc, at, &r) != DAI_OK) break;
        if (mode == DAI_BAKE_AUTO) mode = r.bake;
        if (mode != DAI_BAKE_AUTO) return mode;
        if (!daigame::stands_still(r)) return DAI_BAKE_OFF;
        at = r.parent;
    }
    return mode;
}

class Gatherer {
public:
    explicit Gatherer(const dailight::BakeSettings &settings) { out_.settings = settings; }

    void add_node(dai_node node, int mode) {
        dai_render_instance pieces[MAX_PIECES];
        const dai_entity e = dai_doc_sync_entity(daigame::doc_sync(), node);
        const uint32_t count = e ? dai_scene_entity_instances(daigame::scene(), e, pieces, MAX_PIECES) : 0;
        for (uint32_t i = 0; i < count; ++i) add_piece(node, i, pieces[i], mode);
    }

    void add_light(const daigame::SceneLight &light) {
        for (size_t i = 0; i < light.lamps.size(); ++i) {
            add_lamp(light.lamps[i]);
            if (i < light.owners.size()) out_.lamps.back().group = group_of(light.owners[i]);
        }
        out_.to_sun = vector(light.sun.to_sun);
        out_.sun = rgb(light.sun.color, light.sun.intensity);
        out_.sky.above = rgb(light.environment.sky, light.environment.ambient);
        out_.sky.below = rgb(light.environment.ground, light.environment.ambient);
        out_.sky.dome = light.dome;
        out_.sky.dome.brightness *= light.environment.ambient;
    }

    BakeScene take() { return std::move(out_); }

private:
    void add_piece(dai_node node, uint32_t part, const dai_render_instance &piece, int mode) {
        dai_material_surface surface{};
        dai_render_material_surface(daigame::renderer(), piece.material, &surface);
        if (surface.cutout && surface.coverage < MOSTLY_HOLES && mode != DAI_BAKE_MAP) return;
        if (surface.transparency > 0) return;
        BakeObject o;
        if (!find_shape(piece, &o.shape)) return;
        const size_t triangles = out_.shapes[o.shape].levels[0].triangle_count();
        if (!triangles) return;
        o.mapped = mode == DAI_BAKE_MAP ||
                   (mode == DAI_BAKE_AUTO && !surface.cutout && triangles <= FINELY_BUILT);
        // Instance emissive hands the surface over from being lit to glowing.
        const float glow = std::fmin(std::fmax(piece.emissive, 0.0f), 1.0f);
        const Rgb colour = rgb(surface.albedo) * rgb(piece.color);
        o.albedo = colour * (1 - glow);
        o.emission = rgb(surface.emissive) * (1 - glow) + colour * glow;
        if (dailight::brightness(o.emission) > 0) o.group = group_of(node);
        o.identity.node = node;
        o.identity.part = part;
        o.identity.position = piece.position;
        o.identity.rotation = piece.rotation;
        o.identity.scale = piece.scale;
        out_.objects.push_back(o);
    }

    // The index of the node's lamp group, a new one for a new name; -1 = none.
    int group_of(dai_node node) {
        const std::string name = daigame::light_group_of(node);
        if (name.empty()) return -1;
        const auto known = std::find(out_.groups.begin(), out_.groups.end(), name);
        if (known != out_.groups.end()) return (int)(known - out_.groups.begin());
        out_.groups.push_back(name);
        return (int)out_.groups.size() - 1;
    }

    // One shape for all pieces that are the same mesh at the same size.
    bool find_shape(const dai_render_instance &piece, uint32_t *shape) {
        const auto key = std::make_tuple(piece.mesh, piece.scale.x, piece.scale.y, piece.scale.z, piece.param);
        const auto known = shapes_.find(key);
        if (known != shapes_.end()) { *shape = known->second; return true; }
        BakeShape made;
        if (!read_shape(piece, &made)) return false;
        *shape = shapes_[key] = (uint32_t)out_.shapes.size();
        out_.shapes.push_back(std::move(made));
        return true;
    }

    bool read_shape(const dai_render_instance &piece, BakeShape *out) const {
        dai_renderer *r = daigame::renderer();
        uint32_t vcount = 0, icount = 0;
        for (uint32_t level = 0;
             dai_render_mesh_read(r, piece.mesh, level, nullptr, &vcount, nullptr, &icount, nullptr); ++level) {
            std::vector<dai_vertex> vertices(vcount);
            std::vector<uint32_t> indices(icount);
            dai_render_mesh_read(r, piece.mesh, level, vertices.data(), nullptr, indices.data(), nullptr, nullptr);
            for (const dai_vertex &v : vertices)
                if (v.weights[0] > 0) return false;     // it bends: its weights are no place for a light map
            out->levels.push_back(dailight::in_metres(vertices, indices, piece.scale, piece.param));
        }
        return !out->levels.empty();
    }

    void add_lamp(const dai_light &l) {
        const double DEGREE = 3.14159265358979 / 180.0;
        dailight::BakeLamp lamp;
        lamp.position = vector(l.position);
        lamp.direction = vector(l.direction);
        lamp.color = rgb(l.color, l.intensity);
        lamp.range = l.range;
        lamp.spot = l.type == DAI_LIGHT_SPOT;
        lamp.cos_inner = std::cos(l.inner_deg * DEGREE);
        lamp.cos_outer = std::cos(l.outer_deg * DEGREE);
        lamp.area = l.type == DAI_LIGHT_AREA;
        if (lamp.area) {
            const dailight::V3 right = vector(l.right);
            lamp.half_right = dailight::mul(right, l.width * 0.5);
            lamp.half_up = dailight::mul(dailight::cross(right, lamp.direction), l.height * 0.5);
        }
        lamp.full = l.baked != 0;
        out_.lamps.push_back(lamp);
    }

    BakeScene out_;
    std::map<std::tuple<uint32_t, float, float, float, float>, uint32_t> shapes_;
};

}  // namespace

dailight::BakeScene gather_bake_scene(const dailight::BakeSettings &settings) {
    const dai_doc *doc = daigame::document();
    std::vector<dai_node> nodes(dai_doc_count(doc));
    if (!nodes.empty()) dai_doc_nodes(doc, nodes.data(), (uint32_t)nodes.size());
    Gatherer gatherer(settings);
    for (dai_node node : nodes) {
        const int mode = bake_mode(doc, node);
        if (mode != DAI_BAKE_OFF) gatherer.add_node(node, mode);
    }
    gatherer.add_light(daigame::scene_light());
    return gatherer.take();
}

}  // namespace daiagent

// Turns the entities of a scene into what the renderer draws this frame.

#include "dai_scene_internal.hpp"

#include <cmath>

using namespace daiscene;

namespace {

struct Pose {
    dai_vec3 position{};
    dai_quat rotation{ 0, 0, 0, 1 };
};

dai_vec3 plus(dai_vec3 a, dai_vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }

bool near_to(const dai_vec3 &a, const dai_vec3 &b) {
    const float LIMIT = 1e-3f;          // a millimetre moves no shadow
    return fabsf(a.x - b.x) < LIMIT && fabsf(a.y - b.y) < LIMIT && fabsf(a.z - b.z) < LIMIT;
}

// q and -q are the same turn, so it is the length of the dot product that counts.
bool same_turn(const dai_quat &a, const dai_quat &b) {
    return fabsf(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w) > 0.99999f;
}

// What colour an instance is drawn with.
//
// A renderable with no colour of its own gets one from the palette, so a scene
// of untextured boxes is readable instead of uniformly grey. That guess is a
// MULTIPLIER in the shader, and the day the object is given a material file it
// became a lie: the walls of the example room wear a 256 px raufaser map that
// is very nearly white, and they came out pink, mint and gold - one palette
// entry each, one wall each, and every material in the project looking like a
// different colour of the same mud.
//
// So: a material is the authority on colour. If the entity has one and nobody
// ever chose its colour, the instance goes out white and the material decides.
// A colour somebody DID choose still multiplies - tinting one crate red without
// writing a second material is worth keeping.
dai_vec3 instance_color(const Renderable &r, uint32_t material) {
    return (material && r.auto_colored) ? dai_vec3{ 1.0f, 1.0f, 1.0f } : r.color;
}

// The mesh with the light map on, for as long as the object stands where it was
// lit. Moved, it goes back to its own mesh and the light around it.
void wear_light(const Renderable &r, uint32_t part, dai_render_instance *o) {
    if (part >= r.lit.size() || !r.lit[part].light_map) return;
    const dai_lit_part &l = r.lit[part];
    if (!near_to(l.position, o->position) || !same_turn(l.rotation, o->rotation)) return;
    o->mesh = l.mesh;
    o->light_map = l.light_map;
}

// What the pieces of one entity have in common.
dai_render_instance piece(const Renderable &r, dai_vec3 position, dai_quat rotation, uint32_t mesh, uint32_t material) {
    dai_render_instance o = dai_render_instance_default();
    o.position = position;
    o.rotation = rotation;
    o.mesh = mesh;
    o.color = instance_color(r, material);
    o.material = material;
    o.roughness = r.roughness;
    o.emissive = r.emissive;
    o.flags = r.flags;
    return o;
}

// Every drawable piece of an entity that stands at `at`: the parts of an imported
// model, else its single shape, else the pieces of its compound. Returns how many
// fitted.
uint32_t write_pieces(const Renderable &r, const dai_vec3 &at, const dai_quat &turned, dai_render_instance *out,
                      uint32_t max) {
    uint32_t n = 0;
    if (!r.render_parts.empty()) {
        for (const dai_render_part &p : r.render_parts) {
            if (n >= max) break;
            const dai_vec3 local = plus(mul(p.position, r.scale), r.offset);
            // The PART's material, not the entity's: an imported model is a bag
            // of pieces each with its own.
            dai_render_instance o = piece(r, plus(at, rotate(turned, local)), qmul(turned, p.rotation), p.mesh, p.material);
            o.scale = mul(p.scale, r.scale);
            out[n++] = o;
        }
    } else if (r.parts.empty()) {
        if (!max) return 0;
        dai_render_instance o = piece(r, plus(at, rotate(turned, r.offset)), turned, r.mesh, r.material);
        o.scale = r.scale;
        o.param = r.param;
        out[n++] = o;
    } else {
        for (const dai_compound_part &p : r.parts) {
            if (n >= max) break;
            uint32_t mesh; dai_vec3 scale; float param;
            shape_to_mesh(p.shape, p.half_extent, &mesh, &scale, &param);
            dai_render_instance o = piece(r, plus(at, rotate(turned, p.offset)), qmul(turned, p.rotation), mesh, r.material);
            o.scale = mul(scale, r.scale);
            o.param = param;
            out[n++] = o;
        }
    }
    return n;
}

}  // namespace

extern "C" {

uint32_t dai_scene_instances(dai_scene *s, dai_render_instance *out, uint32_t max, float alpha) {
    if (!s || !out || !max) return 0;
    const uint32_t cap = dai_scene_count(s) + 16;
    if (s->scratch.size() < cap) s->scratch.resize(cap);
    const uint32_t n = dai_get_transforms(s->world, s->scratch.data(), (uint32_t)s->scratch.size(), alpha);

    uint32_t w = 0;
    auto draw = [&](const Renderable &r, const dai_vec3 &at, const dai_quat &turned) {
        const uint32_t made = write_pieces(r, at, turned, out + w, max - w);
        for (uint32_t i = 0; i < made && !r.lit.empty(); ++i) wear_light(r, i, &out[w + i]);
        w += made;
    };
    // Body-less renderables first: their pose is their own.
    for (size_t i = 1; i < s->ents.size() && w < max; ++i) {
        const Renderable &r = s->ents[i];
        if (r.alive && r.visible && r.body == DAI_INVALID_BODY) draw(r, r.tpos, r.trot);
    }
    for (uint32_t i = 0; i < n && w < max; ++i) {
        const dai_transform &t = s->scratch[i];
        auto it = s->by_body.find(t.body);
        if (it == s->by_body.end()) continue;
        const Renderable &r = s->ents[it->second];
        if (r.alive && r.visible) draw(r, t.position, t.rotation);
    }
    return w;
}

uint32_t dai_scene_entity_instances(dai_scene *s, dai_entity e, dai_render_instance *out, uint32_t max) {
    if (!s || !out || e == 0 || e >= s->ents.size() || !s->ents[e].alive || !s->ents[e].visible) return 0;
    const Renderable &r = s->ents[e];
    if (r.body == DAI_INVALID_BODY) return write_pieces(r, r.tpos, r.trot, out, max);
    dai_transform t{};
    if (dai_body_get(s->world, r.body, &t) != DAI_OK) return 0;
    return write_pieces(r, t.position, t.rotation, out, max);
}

dai_result dai_scene_set_light(dai_scene *s, dai_entity e, const dai_lit_part *parts, uint32_t count) {
    if (!s || e == 0 || e >= s->ents.size() || !s->ents[e].alive) return DAI_ERR_NOT_FOUND;
    if (count && !parts) return DAI_ERR_INVALID_ARG;
    s->ents[e].lit.assign(parts, parts + count);
    return DAI_OK;
}

}  // extern "C"

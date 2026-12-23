#include "material.hpp"

#include "noise.hpp"

#include <cmath>

namespace daimodel {

namespace {

double mask_weight(const Mask &m, V3 p, V3 normal) {
    double w = 1;
    double wobble = 0;
    if (m.noise) wobble = fbm(mul(p, 1.0 / m.noise_scale), 4, m.seed + 977u);
    if (m.up) w *= smoothstep(m.up_lo, m.up_hi, normal.y + wobble * 0.8);
    else if (m.noise) w *= smoothstep(m.noise_lo, m.noise_hi, 0.5 + wobble);
    if (m.height) w *= smoothstep(m.y_lo, m.y_hi, p.y + wobble * (m.y_hi - m.y_lo));
    return w;
}

V3 mix(V3 a, V3 b, double t) { return add(a, mul(sub(b, a), t)); }
double mix(double a, double b, double t) { return a + (b - a) * t; }

void apply_texture(const Layer &l, V3 p, V3 normal, double texel, double w, Sample &s) {
    const Sample t = sample(*l.texture, l.projection, p, normal, texel);
    s.color = mix(s.color, v3(t.color.x * l.tint.x, t.color.y * l.tint.y, t.color.z * l.tint.z), w);
    s.emissive = mix(s.emissive, t.emissive, w);
    s.roughness = mix(s.roughness, t.roughness, w);
    s.metallic = mix(s.metallic, t.metallic, w);
    s.occlusion = mix(s.occlusion, t.occlusion, w);
    s.height += t.height * l.relief * w;
}

/* On top of a texture these correct it, without one they are the layer. */
void apply_values(const Layer &l, double w, Sample &s) {
    if (l.has_color) s.color = mix(s.color, l.color, w);
    if (l.roughness >= 0) s.roughness = mix(s.roughness, l.roughness, w);
    if (l.metallic >= 0) s.metallic = mix(s.metallic, l.metallic, w);
}

bool read_mask(const Json *j, Mask &m) {
    if (!j) return true;
    if (j->get("up")) { m.up = true; range(*j, "up", &m.up_lo, &m.up_hi); }
    if (j->get("height")) { m.height = true; range(*j, "height", &m.y_lo, &m.y_hi); }
    if (j->get("noise_scale")) { m.noise = true; m.noise_scale = number(*j, "noise_scale", 1); }
    range(*j, "noise", &m.noise_lo, &m.noise_hi);
    if (j->get("noise")) m.noise = true;
    m.seed = static_cast<uint32_t>(integer(*j, "seed", 1));
    return true;
}

int axis_of(const std::string &name) { return name == "x" ? 0 : (name == "y" ? 1 : (name == "z" ? 2 : -1)); }

bool read_layer(const Json &j, TextureCache &textures, Layer &l, std::string *err) {
    if (j.get("pattern"))
        return fail(err, "a layer has no \"pattern\": name a \"texture\" (docs/DAITEX.md) or give a plain \"color\"");
    const std::string texture = text(j, "texture");
    if (!texture.empty()) {
        l.texture = textures.load(texture, err);
        if (!l.texture) return false;
        l.projection.tile = l.texture->levels[0].tiling_m;
    }
    l.projection.tile = number(j, "tile", l.projection.tile);
    if (l.projection.tile <= 0) return fail(err, "a layer's \"tile\" is a length in metres");
    l.projection.along = axis_of(text(j, "along", "y"));
    if (l.projection.along < 0) return fail(err, "a layer's \"along\" is x, y or z");
    l.relief = number(j, "relief", 1);
    l.tint = vector3(j, "tint", l.tint);
    l.has_color = j.get("color") != nullptr;
    l.color = vector3(j, "color", l.color);
    l.strength = number(j, "strength", 1);
    l.roughness = number(j, "roughness", -1);
    l.metallic = number(j, "metallic", -1);
    return read_mask(j.get("mask"), l.mask);
}

bool read_material(const Json &j, TextureCache &textures, Material &m, std::string *err) {
    m.color = vector3(j, "color", m.color);
    m.roughness = number(j, "roughness", m.roughness);
    m.metallic = number(j, "metallic", 0);
    m.emissive = vector3(j, "emissive", m.emissive);
    const Json *ramp = j.get("gradient");
    for (size_t i = 0; ramp && i < ramp->size(); ++i) m.gradient.push_back(vector3(ramp->at(i), m.color));
    /* baked materials share one atlas and one glTF material, whose emissive
     * factor would make the whole model glow */
    if (m.gradient.empty() && j.get("emissive"))
        return fail(err, "material " + m.name + ": \"emissive\" belongs to \"gradient\" materials, use a texture that glows");
    const Json *layers = j.get("layers");
    for (size_t i = 0; layers && i < layers->size(); ++i) {
        Layer l;
        if (!read_layer(*layers->at(i), textures, l, err)) return false;
        m.layers.push_back(l);
    }
    return true;
}

} // namespace

bool Material::glows() const {
    for (const Layer &l : layers) if (l.texture && l.texture->glows()) return true;
    return false;
}

Sample evaluate(const Material &m, V3 p, V3 normal, double texel) {
    Sample s;
    s.color = m.color;
    s.roughness = m.roughness;
    s.metallic = m.metallic;
    for (const Layer &l : m.layers) {
        const double w = mask_weight(l.mask, p, normal) * l.strength;
        if (w <= 0) continue;
        if (l.texture) apply_texture(l, p, normal, texel, w, s);
        apply_values(l, w, s);
    }
    return s;
}

bool read_materials(const Json *table, const std::string &base_dir, std::map<std::string, Material> &out,
                    std::string *err) {
    TextureCache textures(base_dir);
    out["default"] = Material{};
    out["default"].name = "default";
    if (!table) return true;
    if (table->type != Json::OBJECT) return fail(err, "materials must be an object of name -> material");
    for (const daijson::Member &member : table->members) {
        Material m;
        m.name = member.key;
        if (!read_material(*member.value, textures, m, err)) return false;
        out[member.key] = m;
    }
    return true;
}

} // namespace daimodel

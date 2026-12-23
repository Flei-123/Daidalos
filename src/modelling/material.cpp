#include "material.hpp"

#include "noise.hpp"

#include <cmath>

namespace daimodel {

namespace {

/* Pattern value 0..1 at p; `shade` returns a per cell -1..1 variation. */
double pattern_value(const Layer &l, V3 p, double *shade) {
    const V3 q = v3(p.x / (l.scale * l.stretch.x), p.y / (l.scale * l.stretch.y), p.z / (l.scale * l.stretch.z));
    *shade = 0;
    switch (l.pattern) {
    case Pattern::Flat: return 1.0;
    case Pattern::Fbm: return 0.5 + fbm(q, l.octaves, l.seed);
    case Pattern::Ridged: return ridged(q, l.octaves, l.seed);
    case Pattern::Cells:
    case Pattern::Scales: {
        const Cell c = voronoi(q, l.seed);
        *shade = hash01(c.id) * 2 - 1;
        const double rim = smoothstep(0.0, 0.18, c.f2 - c.f1);
        double v = rim * (1.0 - 0.45 * c.f1 * c.f1);
        /* a scale rises towards its rear edge (+z is the front), which reads
         * as tiles lying over each other */
        if (l.pattern == Pattern::Scales)
            v = rim * (0.55 - 0.6 * (q.z - c.point.z) - 0.15 * c.f1);
        return v < 0 ? 0 : (v > 1 ? 1 : v);
    }
    }
    return 0;
}

double mask_weight(const Mask &m, V3 p, V3 normal, uint32_t seed) {
    double w = 1;
    double wobble = 0;
    if (m.noise) wobble = fbm(mul(p, 1.0 / m.noise_scale), 4, seed + 977u);
    if (m.up) w *= smoothstep(m.up_lo, m.up_hi, normal.y + wobble * 0.8);
    else if (m.noise) w *= smoothstep(m.noise_lo, m.noise_hi, 0.5 + wobble);
    if (m.height) w *= smoothstep(m.y_lo, m.y_hi, p.y + wobble * (m.y_hi - m.y_lo));
    return w;
}

V3 mix_color(V3 a, V3 b, double t) { return add(a, mul(sub(b, a), t)); }

Pattern pattern_of(const std::string &name) {
    if (name == "fbm") return Pattern::Fbm;
    if (name == "ridged") return Pattern::Ridged;
    if (name == "cells") return Pattern::Cells;
    if (name == "scales") return Pattern::Scales;
    return Pattern::Flat;
}

bool read_mask(const Json *j, Mask &m) {
    if (!j) return true;
    if (j->get("up")) { m.up = true; range(*j, "up", &m.up_lo, &m.up_hi); }
    if (j->get("height")) { m.height = true; range(*j, "height", &m.y_lo, &m.y_hi); }
    if (j->get("noise_scale")) { m.noise = true; m.noise_scale = number(*j, "noise_scale", 1); }
    range(*j, "noise", &m.noise_lo, &m.noise_hi);
    if (j->get("noise")) m.noise = true;
    return true;
}

bool read_layer(const Json &j, Layer &l, std::string *err) {
    const std::string name = text(j, "pattern", "flat");
    l.pattern = pattern_of(name);
    if (l.pattern == Pattern::Flat && name != "flat") return fail(err, "unknown material pattern \"" + name + "\"");
    l.scale = number(j, "scale", 1);
    if (l.scale <= 0) return fail(err, "a material layer scale must be positive");
    l.stretch = vector3(j, "stretch", l.stretch);
    l.octaves = integer(j, "octaves", 4);
    l.seed = static_cast<uint32_t>(integer(j, "seed", 1));
    range(j, "range", &l.lo, &l.hi);
    l.invert = flag(j, "invert", false);
    l.has_color = j.get("color") != nullptr;
    l.color = vector3(j, "color", l.color);
    l.strength = number(j, "strength", 1);
    l.vary = number(j, "vary", 0);
    l.roughness = number(j, "roughness", -1);
    l.metallic = number(j, "metallic", -1);
    l.height = number(j, "height", 0);
    return read_mask(j.get("mask"), l.mask);
}

bool read_material(const Json &j, Material &m, std::string *err) {
    m.color = vector3(j, "color", m.color);
    m.roughness = number(j, "roughness", m.roughness);
    m.metallic = number(j, "metallic", 0);
    m.emissive = vector3(j, "emissive", m.emissive);
    const Json *ramp = j.get("gradient");
    for (size_t i = 0; ramp && i < ramp->size(); ++i) m.gradient.push_back(vector3(ramp->at(i), m.color));
    /* baked materials share one atlas and one glTF material, whose emissive
     * factor would make the whole model glow */
    if (m.gradient.empty() && j.get("emissive"))
        return fail(err, "material " + m.name + ": emissive needs a \"gradient\" material");
    const Json *layers = j.get("layers");
    for (size_t i = 0; layers && i < layers->size(); ++i) {
        Layer l;
        if (!read_layer(*layers->at(i), l, err)) return false;
        m.layers.push_back(l);
    }
    return true;
}

} // namespace

Sample evaluate(const Material &m, V3 p, V3 normal) {
    Sample s;
    s.color = m.color;
    s.roughness = m.roughness;
    s.metallic = m.metallic;
    for (const Layer &l : m.layers) {
        double shade = 0;
        double v = pattern_value(l, p, &shade);
        v = smoothstep(l.lo, l.hi, v);
        if (l.invert) v = 1 - v;
        const double w = mask_weight(l.mask, p, normal, l.seed);
        if (l.has_color) s.color = mix_color(s.color, l.color, v * w * l.strength);
        if (l.vary > 0) s.color = mul(s.color, 1 + shade * l.vary * w);
        if (l.roughness >= 0) s.roughness += (l.roughness - s.roughness) * v * w;
        if (l.metallic >= 0) s.metallic += (l.metallic - s.metallic) * v * w;
        s.height += l.height * v * w;
    }
    return s;
}

bool read_materials(const Json *table, std::map<std::string, Material> &out, std::string *err) {
    out["default"] = Material{};
    out["default"].name = "default";
    if (!table) return true;
    if (table->type != Json::OBJECT) return fail(err, "materials must be an object of name -> material");
    for (const daijson::Member &member : table->members) {
        Material m;
        m.name = member.key;
        if (!read_material(*member.value, m, err)) return false;
        out[member.key] = m;
    }
    return true;
}

} // namespace daimodel

#include "material.hpp"

#include "weathering.hpp"

namespace daimodel {

namespace {

V3 mix(V3 a, V3 b, double t) { return add(a, mul(sub(b, a), t)); }
double mix(double a, double b, double t) { return a + (b - a) * t; }

void blend(const Sample &from, double w, Sample &s) {
    s.color = mix(s.color, from.color, w);
    s.emissive = mix(s.emissive, from.emissive, w);
    s.roughness = mix(s.roughness, from.roughness, w);
    s.metallic = mix(s.metallic, from.metallic, w);
    s.occlusion = mix(s.occlusion, from.occlusion, w);
    s.height = mix(s.height, from.height, w);
    s.charred = mix(s.charred, from.charred, w);
}

void apply_texture(const Layer &l, V3 p, V3 normal, double texel, double w, Sample &s) {
    Sample t = sample(*l.texture, l.projection, p, normal, texel);
    t.color = v3(t.color.x * l.tint.x, t.color.y * l.tint.y, t.color.z * l.tint.z);
    t.height = s.height + t.height * l.relief;       /* layers pile up */
    t.charred = s.charred;
    blend(t, w, s);
}

/* Where two paths meet, both patterns are laid down, the weaker one on top by
 * its share. */
void apply_along(const Layer &l, V3 p, V3 normal, double texel, double w, Sample &s) {
    if (l.flow.empty()) return apply_texture(l, p, normal, texel, w, s);
    Flow::Straight at[Flow::kMost];
    const int count = l.flow.straighten(p, normal, at);
    Sample mixed = s;
    apply_texture(l, at[0].p, at[0].normal, texel, w, mixed);
    if (count > 1) {
        Sample second = s;
        apply_texture(l, at[1].p, at[1].normal, texel, w, second);
        blend(second, at[1].weight, mixed);
    }
    s = mixed;
}

/* On top of a texture these correct it, without one they are the layer; a tint alone is a film
 * that lets show what is below. */
void apply_values(const Layer &l, double w, Sample &s) {
    if (!l.texture && !l.has_color) s.color = mix(s.color, v3(s.color.x * l.tint.x, s.color.y * l.tint.y, s.color.z * l.tint.z), w);
    if (l.has_color) s.color = mix(s.color, l.color, w);
    if (l.roughness >= 0) s.roughness = mix(s.roughness, l.roughness, w);
    if (l.metallic >= 0) s.metallic = mix(s.metallic, l.metallic, w);
    if (l.charred >= 0) s.charred = mix(s.charred, l.charred, w);
    s.height += l.raise * w;
}

/* "along": an axis, or paths the pattern follows. */
bool read_along(const Json &j, const Skeleton &skeleton, Layer &l, std::string *err) {
    const Json *along = j.get("along");
    if (along && along->type == Json::ARRAY) {
        l.projection.along = 2;                      /* a straightened body lies along z */
        return Flow::read(*along, skeleton, l.flow, err);
    }
    l.projection.along = axis_of(text(j, "along", "y"));
    return l.projection.along >= 0 || fail(err, "a layer's \"along\" is x, y, z or a list of paths");
}

bool read_layer(const Json &j, const Skeleton &skeleton, TextureCache &textures, Layer &l, std::string *err) {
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
    if (!read_along(j, skeleton, l, err)) return false;
    l.relief = number(j, "relief", 1);
    l.tint = vector3(j, "tint", l.tint);
    l.has_color = j.get("color") != nullptr;
    l.color = vector3(j, "color", l.color);
    l.strength = number(j, "strength", 1);
    l.roughness = number(j, "roughness", -1);
    l.metallic = number(j, "metallic", -1);
    l.charred = number(j, "charred", -1);
    if (l.charred > 1) return fail(err, "a layer's \"charred\" is 0..1");
    l.raise = number(j, "raise", 0);
    return read_mask(j.get("mask"), skeleton, textures, l.mask, err);
}

bool read_layers(const Json *layers, const Skeleton &skeleton, TextureCache &textures, std::vector<Layer> &out, std::string *err) {
    for (size_t i = 0; layers && i < layers->size(); ++i) {
        out.emplace_back();
        if (!read_layer(*layers->at(i), skeleton, textures, out.back(), err)) return false;
    }
    return true;
}

/* Ready made layers, stronger or weaker, coarser or finer, on top of the material's own. */
bool read_weathered(const Json *list, const Skeleton &skeleton, TextureCache &textures, Material &m, std::string *err) {
    for (size_t i = 0; list && i < list->size(); ++i) {
        const Json &j = *list->at(i);
        daijson::Document preset;
        if (!open_weathering(text(j, "with"), preset, err)) return false;
        std::vector<Layer> layers;
        if (!read_layers(preset.root()->get("layers"), skeleton, textures, layers, err)) return false;
        const double amount = number(j, "amount", 0.5), size = number(j, "size", 1);
        if (amount < 0 || amount > 1 || size <= 0) return fail(err, "material " + m.name + ": \"weathered\" has an \"amount\" of 0..1 and a \"size\" above 0");
        for (Layer &l : layers) {
            weather(l, amount, size, static_cast<uint32_t>(integer(j, "seed", 1)));
            m.layers.push_back(l);
        }
    }
    return true;
}

bool read_pictures(const Json &cutout, std::vector<const Json *> &out) {
    const Json *several = cutout.get("pictures");
    const size_t count = several ? several->size() : 1;
    for (size_t i = 0; i < count; ++i) {
        const Json *parts = (several ? *several->at(i) : cutout).get("parts");
        if (!parts || !parts->size()) return false;
        out.push_back(parts);
    }
    return count > 0;
}

bool read_glass(const Json &j, Material &m, std::string *err) {
    m.transparency = number(j, "transparency", 0);
    if (m.transparency < 0 || m.transparency > 1) return fail(err, "material " + m.name + ": \"transparency\" is 0..1");
    if (m.gradient.empty() && m.transparency > 0)
        return fail(err, "material " + m.name + ": \"transparency\" belongs to \"gradient\" materials");
    m.thickness = number(j, "thickness", 0);
    m.refraction = number(j, "refraction", m.refraction);
    if (m.thickness < 0) return fail(err, "material " + m.name + ": \"thickness\" is metres of glass");
    if (m.refraction < 1 || m.refraction > 3) return fail(err, "material " + m.name + ": \"refraction\" is 1..3, glass has 1.5");
    if (m.transparency <= 0 && (m.thickness > 0 || j.get("refraction")))
        return fail(err, "material " + m.name + ": \"thickness\" and \"refraction\" belong to glass, give it a \"transparency\"");
    return true;
}

bool read_material(const Json &j, const Skeleton &skeleton, TextureCache &textures, Material &m, std::string *err) {
    m.color = vector3(j, "color", m.color);
    m.roughness = number(j, "roughness", m.roughness);
    m.metallic = number(j, "metallic", 0);
    m.emissive = vector3(j, "emissive", m.emissive);
    const Json *ramp = j.get("gradient");
    for (size_t i = 0; ramp && i < ramp->size(); ++i) m.gradient.push_back(vector3(ramp->at(i), m.color));
    if (const Json *cutout = j.get("cutout")) {
        if (!read_pictures(*cutout, m.pictures))
            return fail(err, "material " + m.name + ": a \"cutout\" has \"parts\", or \"pictures\" with \"parts\" each");
        m.cutout_size = integer(*cutout, "size", m.cutout_size);
        if (m.cutout_size < 16 || m.cutout_size > 2048)
            return fail(err, "material " + m.name + ": the \"size\" of a \"cutout\" is 16..2048");
        if (!m.gradient.empty()) return fail(err, "material " + m.name + ": \"cutout\" or \"gradient\", not both");
    }
    /* baked materials share one atlas and one glTF material, whose emissive
     * factor would make the whole model glow */
    if (m.gradient.empty() && j.get("emissive"))
        return fail(err, "material " + m.name + ": \"emissive\" belongs to \"gradient\" materials, use a texture that glows");
    if (!m.gradient.empty() && j.get("along")) {
        m.ramp_axis = axis_of(text(j, "along"));
        if (m.ramp_axis < 0) return fail(err, "material " + m.name + ": a gradient runs \"along\" x, y or z");
    }
    if (!read_glass(j, m, err)) return false;
    m.translucency = number(j, "translucency", 0);
    if (m.translucency < 0 || m.translucency > 1) return fail(err, "material " + m.name + ": \"translucency\" is 0..1");
    if (m.gradient.empty() && !m.cut() && m.translucency > 0)
        return fail(err, "material " + m.name + ": \"translucency\" belongs to \"gradient\" and \"cutout\" materials");
    m.embers = number(j, "embers", 0);
    if (!m.baked() && m.embers > 0)
        return fail(err, "material " + m.name + ": \"embers\" belongs to materials with \"charred\" layers");
    return read_layers(j.get("layers"), skeleton, textures, m.layers, err) &&
           read_weathered(j.get("weathered"), skeleton, textures, m, err);
}

} // namespace

bool Material::glows() const {
    for (const Layer &l : layers) if (l.texture && l.texture->glows()) return true;
    return false;
}

bool Material::burns() const {
    for (const Layer &l : layers) if (l.charred > 0) return true;
    return false;
}

bool Material::wants_form() const {
    for (const Layer &l : layers) if (l.mask.worn.on) return true;
    return false;
}

Sample evaluate(const Material &m, V3 p, V3 normal, double texel, const Place *place) {
    Sample s;
    s.color = m.color;
    s.roughness = m.roughness;
    s.metallic = m.metallic;
    return evaluate(m, s, p, normal, texel, place);
}

Sample evaluate(const Material &m, const Sample &start, V3 p, V3 normal, double texel, const Place *place) {
    Sample s = start;
    for (const Layer &l : m.layers) {
        const double w = mask_weight(l.mask, p, normal, texel, place) * l.strength;
        if (w <= 0) continue;
        if (l.texture) apply_along(l, p, normal, texel, w, s);
        apply_values(l, w, s);
    }
    return s;
}

bool read_materials(const Json *table, const std::string &base_dir, const Skeleton &skeleton,
                    std::map<std::string, Material> &out, std::string *err) {
    TextureCache textures(base_dir);
    out["default"] = Material{};
    out["default"].name = "default";
    if (!table) return true;
    if (table->type != Json::OBJECT) return fail(err, "materials must be an object of name -> material");
    for (const daijson::Member &member : table->members) {
        Material m;
        m.name = member.key;
        if (!read_material(*member.value, skeleton, textures, m, err)) return false;
        out[member.key] = m;
    }
    return true;
}

} // namespace daimodel

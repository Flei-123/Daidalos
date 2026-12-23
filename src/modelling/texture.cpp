#include "texture.hpp"

#include "daitex/library.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const int kSmallestLevel = 16;
/* how sharply one projection hands over to the next */
const int kBlendSharpness = 8;

using daitex::Field;
using daitex::Surface;

Field Surface::*const kFields[] = { &Surface::base_color, &Surface::occlusion, &Surface::roughness,
                                    &Surface::metallic, &Surface::height, &Surface::emissive };

Field halved(const Field &from) {
    Field to;
    std::copy(from.flat, from.flat + 3, to.flat);
    if (from.is_flat()) return to;
    const daitex::View in(from.image, -1);
    to.image.reset(from.image.size / 2, from.image.channels);
    float *px = to.image.px.data();
    for (int y = 0; y < (int)to.image.size; ++y)
        for (int x = 0; x < (int)to.image.size; ++x)
            for (int c = 0; c < to.image.channels; ++c)
                *px++ = 0.25f * (in.wrapped(2 * x, 2 * y, c) + in.wrapped(2 * x + 1, 2 * y, c) +
                                 in.wrapped(2 * x, 2 * y + 1, c) + in.wrapped(2 * x + 1, 2 * y + 1, c));
    return to;
}

Surface halved(const Surface &from) {
    Surface to;
    to.size = from.size / 2;
    to.tiling_m = from.tiling_m;
    to.relief_m = from.relief_m;
    to.glows = from.glows;
    for (Field Surface::*field : kFields) to.*field = halved(from.*field);
    return to;
}

double axis(V3 v, int i) { return i == 0 ? v.x : (i == 1 ? v.y : v.z); }

const Surface &level_for(const Texture &t, double tile, double texel) {
    const double pixels = texel * t.levels[0].size / tile;   /* texture pixels per atlas texel */
    size_t level = 0;
    for (double covered = 2; covered <= pixels * 1.5 && level + 1 < t.levels.size(); covered *= 2) ++level;
    return t.levels[level];
}

V3 colour(const Field &f, float u, float v) { return v3(f.sample(u, v, 0), f.sample(u, v, 1), f.sample(u, v, 2)); }

} // namespace

Sample sample(const Texture &t, const Projection &projection, V3 p, V3 normal, double texel) {
    const Surface &s = level_for(t, projection.tile, texel);
    double weight[3], sum = 0;
    for (int k = 0; k < 3; ++k) {
        const double n = axis(normal, k), n2 = n * n;
        weight[k] = 1;
        for (int i = 0; i < kBlendSharpness / 2; ++i) weight[k] *= n2;
        sum += weight[k];
    }
    Sample out;
    out.color = v3(0, 0, 0);
    out.roughness = out.metallic = out.occlusion = out.height = 0;
    for (int k = 0; k < 3; ++k) {
        const double w = sum > 0 ? weight[k] / sum : 1.0 / 3;
        if (w < 0.004) continue;
        /* v runs down in a picture, so the texture's top points up the axis */
        const bool head_on = k == projection.along;
        const int across = head_on ? (k + 1) % 3 : 3 - k - projection.along;
        const int down = head_on ? (k + 2) % 3 : projection.along;
        const float u = float(axis(p, across) / projection.tile), v = float(-axis(p, down) / projection.tile);
        out.color = add(out.color, mul(colour(s.base_color, u, v), w));
        out.emissive = add(out.emissive, mul(colour(s.emissive, u, v), w));
        out.roughness += w * s.roughness.sample(u, v);
        out.metallic += w * s.metallic.sample(u, v);
        out.occlusion += w * s.occlusion.sample(u, v);
        out.height += w * s.height.sample(u, v);
    }
    out.height *= s.relief_m * projection.tile / s.tiling_m;
    return out;
}

std::shared_ptr<const Texture> TextureCache::load(const std::string &reference, std::string *err) {
    std::shared_ptr<const Texture> &entry = loaded_[reference];
    if (entry) return entry;
    daitex::Graph graph;
    std::string why;
    if (!daitex::load_reference(reference, base_dir_, &graph, &why)) {
        fail(err, "texture: " + why);
        return nullptr;
    }
    auto texture = std::make_shared<Texture>();
    texture->levels.resize(1);
    if (!daitex::evaluate(graph, &texture->levels[0])) {
        fail(err, "texture " + reference + ": nothing to bake");
        return nullptr;
    }
    while (texture->levels.back().size / 2 >= uint32_t(kSmallestLevel))
        texture->levels.push_back(halved(texture->levels.back()));
    entry = texture;
    return entry;
}

} // namespace daimodel

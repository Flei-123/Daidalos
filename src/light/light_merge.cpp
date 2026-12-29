// Appending the light maps of several bakes and resampling their probe grids.
#include "light_merge.hpp"

#include <algorithm>
#include <cmath>

namespace dailight {
namespace {

const uint32_t MOST_PROBES_PER_AXIS = 96;   // 3D textures and memory stay modest
const size_t VALUES = 12;                   // per probe, see ProbeGrid::values

struct Grid {
    const ProbeGrid *probes;
    const BakedLight *light;
    dai_vec3 origin;
};

float axis(const dai_vec3 &v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

// Metres `at` lies outside the grid, 0 inside.
float outside(const Grid &g, const dai_vec3 &at) {
    float sum = 0;
    for (int i = 0; i < 3; ++i) {
        const float low = axis(g.origin, i), high = low + (float)(g.probes->count[i] - 1) * g.probes->spacing;
        const float d = std::max({ low - axis(at, i), axis(at, i) - high, 0.0f });
        sum += d * d;
    }
    return std::sqrt(sum);
}

const Grid *grid_at(const std::vector<Grid> &grids, const dai_vec3 &at) {
    const Grid *best = nullptr;
    float nearest = 0;
    for (const Grid &g : grids) {
        const float d = std::max(outside(g, at) - g.probes->spacing * 0.5f, 0.0f);
        if (!best || d <= nearest) { best = &g; nearest = d; }
    }
    return best;
}

void sample(const Grid &g, const std::vector<float> &values, const dai_vec3 &at, float *out) {
    const ProbeGrid &p = *g.probes;
    uint32_t low[3];
    float part[3];
    for (int i = 0; i < 3; ++i) {
        const float x = std::clamp((axis(at, i) - axis(g.origin, i)) / p.spacing, 0.0f, (float)(p.count[i] - 1));
        low[i] = std::min((uint32_t)x, p.count[i] > 1 ? p.count[i] - 2 : 0);
        part[i] = std::min(x - (float)low[i], 1.0f);
    }
    for (int corner = 0; corner < 8; ++corner) {
        float weight = 1;
        uint32_t c[3];
        for (int i = 0; i < 3; ++i) {
            const bool up = (corner >> i) & 1;
            c[i] = std::min(low[i] + (up ? 1u : 0u), p.count[i] - 1);
            weight *= up ? part[i] : 1 - part[i];
        }
        const size_t from = VALUES * (c[0] + (size_t)p.count[0] * (c[1] + (size_t)p.count[1] * c[2]));
        for (size_t v = 0; v < VALUES; ++v) out[v] += weight * values[from + v];
    }
}

// An empty grid around all of them, as fine as the finest one if that fits.
ProbeGrid around(const std::vector<Grid> &grids) {
    ProbeGrid out;
    dai_vec3 low = grids[0].origin, high = grids[0].origin;
    out.spacing = grids[0].probes->spacing;
    for (const Grid &g : grids) {
        out.spacing = std::min(out.spacing, g.probes->spacing);
        const float s = g.probes->spacing;
        low = { std::min(low.x, g.origin.x), std::min(low.y, g.origin.y), std::min(low.z, g.origin.z) };
        high = { std::max(high.x, g.origin.x + (float)(g.probes->count[0] - 1) * s),
                 std::max(high.y, g.origin.y + (float)(g.probes->count[1] - 1) * s),
                 std::max(high.z, g.origin.z + (float)(g.probes->count[2] - 1) * s) };
    }
    const float widest = std::max({ high.x - low.x, high.y - low.y, high.z - low.z });
    out.spacing = std::max(out.spacing, widest / (float)(MOST_PROBES_PER_AXIS - 1));
    out.origin = low;
    for (int i = 0; i < 3; ++i)
        out.count[i] = (uint32_t)std::ceil((axis(high, i) - axis(low, i)) / out.spacing - 1e-3f) + 1;
    return out;
}

const LightGroup *group_of(const BakedLight &light, const std::string &name) {
    for (const LightGroup &g : light.groups)
        if (g.name == name) return &g;
    return nullptr;
}

void merge_probes(const std::vector<Grid> &grids, BakedLight *out) {
    if (grids.empty()) return;
    ProbeGrid &p = out->probes = around(grids);
    p.values.assign(p.size() * VALUES, 0.0f);
    for (LightGroup &group : out->groups) group.probes.assign(p.size() * VALUES, 0.0f);
    size_t n = 0;
    for (uint32_t z = 0; z < p.count[2]; ++z)
        for (uint32_t y = 0; y < p.count[1]; ++y)
            for (uint32_t x = 0; x < p.count[0]; ++x, n += VALUES) {
                const dai_vec3 at{ p.origin.x + (float)x * p.spacing, p.origin.y + (float)y * p.spacing,
                                   p.origin.z + (float)z * p.spacing };
                const Grid &from = *grid_at(grids, at);
                sample(from, from.probes->values, at, &p.values[n]);
                for (LightGroup &group : out->groups) {
                    const LightGroup *own = group_of(*from.light, group.name);
                    if (own && !own->probes.empty()) sample(from, own->probes, at, &group.probes[n]);
                }
            }
}

void append_pieces(const PlacedLight &placed, uint32_t first_page, bool with_map, BakedLight *out) {
    const uint32_t first_mesh = (uint32_t)out->meshes.size();
    const BakedLight &in = *placed.light;
    out->meshes.insert(out->meshes.end(), in.meshes.begin(), in.meshes.end());
    if (!with_map) return;
    for (LitPart part : in.parts) {
        part.node += placed.first_node;
        part.mesh += first_mesh;
        part.page += first_page;
        part.position = { part.position.x + placed.offset.x, part.position.y + placed.offset.y,
                          part.position.z + placed.offset.z };
        out->parts.push_back(part);
    }
}

}  // namespace

BakedLight merge_lights(const std::vector<PlacedLight> &lights) {
    BakedLight out;
    std::vector<Grid> grids;
    for (const PlacedLight &placed : lights)
        if (!out.page_size && placed.light->pages) out.page_size = placed.light->page_size;
    const size_t texels = (size_t)out.page_size * out.page_size;
    for (const PlacedLight &placed : lights) {
        const BakedLight &in = *placed.light;
        out.key = out.key * 1099511628211ull ^ (in.key + placed.first_node);
        const bool with_map = in.pages && in.page_size == out.page_size;
        const uint32_t first_page = out.pages;
        append_pieces(placed, first_page, with_map, &out);
        if (with_map) {
            out.pages += in.pages;
            out.irradiance.insert(out.irradiance.end(), in.irradiance.begin(), in.irradiance.end());
            out.direction.insert(out.direction.end(), in.direction.begin(), in.direction.end());
        }
        for (const LightGroup &group : in.groups) {
            auto at = std::find_if(out.groups.begin(), out.groups.end(),
                                   [&](const LightGroup &g) { return g.name == group.name; });
            if (at == out.groups.end()) {
                out.groups.push_back(LightGroup{ group.name, 0, {}, {} });
                at = out.groups.end() - 1;
            }
            at->power += group.power;
            at->irradiance.resize(texels * first_page, 0u);     // dark on everything before
            if (with_map) at->irradiance.insert(at->irradiance.end(), group.irradiance.begin(), group.irradiance.end());
        }
        if (in.probes.size())
            grids.push_back({ &in.probes, &in, { in.probes.origin.x + placed.offset.x,
                                                 in.probes.origin.y + placed.offset.y,
                                                 in.probes.origin.z + placed.offset.z } });
    }
    for (LightGroup &group : out.groups) group.irradiance.resize(texels * out.pages, 0u);
    merge_probes(grids, &out);
    return out;
}

}  // namespace dailight

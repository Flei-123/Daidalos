#include "probes.hpp"

#include "../../dai_parallel.hpp"

#include <algorithm>

namespace dailight {

namespace {

const uint32_t DIRECTIONS = 384;
const double   FINEST = 0.75, MOST_PROBES = 24000;
/* A probe that sees this share of back sides sits in a wall. */
const double BURIED = 0.2;

struct Probe {
    float values[12] = {};
    bool  buried = false;
};

void add_radiance(Probe *p, const Rgb &c, V3 dir, float weight) {
    const float colour[3] = { c.r, c.g, c.b };
    const float along[4] = { (float)dir.x, (float)dir.y, (float)dir.z, 1.0f };
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 4; ++k) p->values[i * 4 + k] += colour[i] * along[k] * weight;
}

Probe bake_probe(const Tracer &tracer, V3 at, uint32_t seed, const std::vector<Rgb> &leaving) {
    Probe probe;
    const Pattern pattern(seed);
    uint32_t backs = 0;
    for (uint32_t i = 0; i < DIRECTIONS; ++i) {
        double u, v;
        pattern.at(i, &u, &v);
        const V3 dir = sphere_direction(u, v);
        const Glimpse seen = tracer.look(at, dir, leaving);
        backs += seen.inside;
        add_radiance(&probe, seen.light, dir, 1.0f / DIRECTIONS);
    }
    probe.buried = backs > BURIED * DIRECTIONS;
    const Arriving glow = tracer.glow_in_air(at, seed);
    const float bright = brightness(glow.light);
    if (bright <= 0) return probe;
    /* one direction for all colours: a lamp shade and a neon tube are far apart */
    const float colour[3] = { glow.light.r, glow.light.g, glow.light.b };
    const double along[4] = { glow.from.x / bright, glow.from.y / bright, glow.from.z / bright, 1 };
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 4; ++k) probe.values[i * 4 + k] += colour[i] * (float)along[k];
    return probe;
}

ProbeGrid layout(const BakeScene &scene, const LightPoints &points) {
    V3 lo = v3(1e30, 1e30, 1e30), hi = v3(-1e30, -1e30, -1e30);
    for (const LightPoint &p : points.points) {
        if (!p.used()) continue;
        lo = v3(std::min(lo.x, p.position.x), std::min(lo.y, p.position.y), std::min(lo.z, p.position.z));
        hi = v3(std::max(hi.x, p.position.x), std::max(hi.y, p.position.y), std::max(hi.z, p.position.z));
    }
    ProbeGrid g;
    if (lo.x > hi.x) return g;
    const V3 size = sub(hi, lo);
    double spacing = scene.settings.probe_spacing;
    if (spacing <= 0) {
        spacing = FINEST;
        while ((size.x / spacing + 1) * (size.y / spacing + 1) * (size.z / spacing + 1) > MOST_PROBES) spacing *= 1.25;
    }
    /* Half a step inside the bounds: a floor probe would sit in the floor. */
    const double extent[3] = { size.x, size.y, size.z }, start[3] = { lo.x, lo.y, lo.z };
    float origin[3];
    for (int a = 0; a < 3; ++a) {
        g.count[a] = (uint32_t)std::max(2.0, std::ceil(extent[a] / spacing));
        origin[a] = (float)(start[a] + (extent[a] - (g.count[a] - 1) * spacing) * 0.5);
    }
    g.origin = { origin[0], origin[1], origin[2] };
    g.spacing = (float)spacing;
    return g;
}

/* A probe in a wall takes the mean of its good neighbours, again and again,
 * until none is left: the GPU blends across them. */
void fill_buried_probes(const ProbeGrid &g, std::vector<Probe> *probes) {
    const int nx = (int)g.count[0], ny = (int)g.count[1], nz = (int)g.count[2];
    for (bool changed = true; changed;) {
        changed = false;
        const std::vector<Probe> was = *probes;
        for (int i = 0; i < (int)was.size(); ++i) {
            if (!was[i].buried) continue;
            const int at[3] = { i % nx, i / nx % ny, i / (nx * ny) };
            const int size[3] = { nx, ny, nz }, stride[3] = { 1, nx, nx * ny };
            Probe sum;
            int count = 0;
            for (int a = 0; a < 3; ++a)
                for (int side = -1; side <= 1; side += 2) {
                    if (at[a] + side < 0 || at[a] + side >= size[a]) continue;
                    const Probe &n = was[i + side * stride[a]];
                    if (n.buried) continue;
                    for (int k = 0; k < 12; ++k) sum.values[k] += n.values[k];
                    ++count;
                }
            if (!count) continue;
            for (float &v : sum.values) v /= (float)count;
            (*probes)[i] = sum;
            changed = true;
        }
    }
}

} // namespace

ProbeGrid bake_probes(const BakeScene &scene, const Tracer &tracer, const LightPoints &points,
                      const std::vector<Rgb> &leaving) {
    ProbeGrid g = layout(scene, points);
    std::vector<Probe> probes(g.size());
    daipar::for_rows((int)probes.size(), [&](int i) {
        const uint32_t x = i % g.count[0], y = i / g.count[0] % g.count[1], z = i / (g.count[0] * g.count[1]);
        const V3 at = v3(g.origin.x + x * (double)g.spacing, g.origin.y + y * (double)g.spacing,
                         g.origin.z + z * (double)g.spacing);
        probes[i] = bake_probe(tracer, at, scramble((uint32_t)i + 77u), leaving);
    }, 16);
    fill_buried_probes(g, &probes);
    for (const Probe &p : probes) g.values.insert(g.values.end(), p.values, p.values + 12);
    return g;
}

} // namespace dailight

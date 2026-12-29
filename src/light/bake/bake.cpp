// The order of a bake: points, what the lamps put on them, then light sent from
// surface to surface, then smoothing, packing and the probes.
#include "bake.hpp"

#include "../../dai_parallel.hpp"
#include "probes.hpp"
#include "smoothing.hpp"
#include "tracer.hpp"

#include "dai_baked_light.h"

#include <algorithm>
#include <chrono>

namespace dailight {

namespace {

/* Raise it when the baker changes: stored light is then made anew. */
const uint32_t BAKER_VERSION = 2;
const int POINTS_AT_ONCE = 64;
/* A point that sees this share of back sides lies in or under something. */
const double BURIED = 0.25;
/* Echoes are gathered blindly and grainy, lamps are aimed at and are not. */
const int ECHO_PASSES = 3, OWN_PASSES = 1;

/* The most a single ray may add, as a share of all light that arrives. A lamp
 * a hand away from a wall leaves a spot there that one ray in thousands finds. */
const float MOST_OF_ONE_RAY = 1.0f / 6;

struct Seen { Rgb light; V3 dir; };

Arriving without_strays(const std::vector<Seen> &seen, uint32_t rays) {
    float total = 0;
    for (const Seen &s : seen) total += brightness(s.light);
    const float most = total * MOST_OF_ONE_RAY;
    Arriving in;
    for (const Seen &s : seen) {
        const float bright = brightness(s.light);
        in.add_from(bright > most && bright > 0 ? s.light * (most / bright) : s.light, s.dir);
    }
    in.scale(1.0f / rays);
    return in;
}

struct Baker {
    const LightPoints &points;
    const Tracer      &tracer;
    std::vector<Rgb>      live;         /* arrives from what the renderer draws itself */
    std::vector<Arriving> own;          /* arrives and only the map knows about it */
    std::vector<Arriving> bounced;
    std::vector<uint8_t>  buried;
    std::vector<Rgb>      leaving;

    Baker(const LightPoints &p, const Tracer &t) : points(p), tracer(t) {
        const size_t n = p.points.size();
        live.resize(n); own.resize(n); bounced.resize(n); buried.resize(n); leaving.resize(n);
    }

    template <class Each> void each_point(const Each &each) const {
        daipar::for_rows((int)points.points.size(), [&](int i) {
            if (points.points[i].used()) each((size_t)i);
        }, POINTS_AT_ONCE);
    }

    void light_directly() {
        each_point([&](size_t i) {
            const uint32_t seed = scramble((uint32_t)i);
            live[i] = tracer.live_light(points.points[i], seed).light;
            own[i] = tracer.baked_light(points.points[i], seed);
        });
    }

    void reflect() {
        each_point([&](size_t i) {
            leaving[i] = (live[i] + own[i].light + bounced[i].light) * tracer.albedo_at(i);
        });
    }

    void gather(uint32_t samples, uint32_t round) {
        each_point([&](size_t i) {
            const LightPoint &p = points.points[i];
            const Frame frame(p.normal);
            const Pattern pattern(scramble((uint32_t)i) + round * 0x632be5abu);
            const V3 from = lifted(p);
            std::vector<Seen> seen;
            seen.reserve(samples);
            uint32_t backs = 0;
            for (uint32_t s = 0; s < samples; ++s) {
                double u, v;
                pattern.at(s, &u, &v);
                const V3 dir = cosine_direction(frame, u, v);
                if (dot(dir, p.face) <= 0) continue;    /* below a surface with a bent normal */
                const Glimpse glimpse = tracer.look(from, dir, leaving);
                backs += glimpse.inside;
                seen.push_back({ glimpse.light, dir });
            }
            bounced[i] = without_strays(seen, samples);
            buried[i] = backs > BURIED * samples;
        });
    }

    void run(const BakeSettings &settings) {
        light_directly();
        const uint32_t rough = std::max(16u, settings.samples / 4);
        for (uint32_t b = 1; b <= settings.bounces; ++b) {
            reflect();
            gather(b == settings.bounces ? settings.samples : rough, b);
            fill_buried(points, buried, &bounced);
            smooth(points, ECHO_PASSES, &bounced);
        }
        fill_buried(points, buried, &own);
        smooth(points, OWN_PASSES, &own);
        reflect();
    }
};

uint8_t to_byte(double v) { return (uint8_t)std::min(255.0, std::max(0.0, std::floor(v * 255 + 0.5))); }

/* The mean direction, shortened where light comes from all around. `share` is
 * what the shader divides by, so the flat surface shows the plain value. */
void pack_direction(const Arriving &in, V3 normal, uint8_t out[4]) {
    const double bright = brightness(in.light);
    const V3 d = bright > 1e-9 ? mul(in.from, 0.5 / bright) : v3(0, 0, 0);
    out[0] = to_byte(d.x + 0.5);
    out[1] = to_byte(d.y + 0.5);
    out[2] = to_byte(d.z + 0.5);
    out[3] = to_byte(dot(normal, d) + 0.5);
}

void write_pages(const Baker &baker, BakedLight *out) {
    const LightPoints &points = baker.points;
    out->page_size = points.page_size;
    out->pages = points.pages;
    const size_t page_texels = (size_t)out->page_size * out->page_size;
    out->irradiance.assign(page_texels * out->pages, 0);
    out->direction.assign(out->irradiance.size() * 4, 128);
    for (const ObjectPoints &o : points.objects)
        for (size_t i = 0; o.width && i < o.count(); ++i) {
            const LightPoint &p = points.points[o.first + i];
            if (!p.used()) continue;
            Arriving in = baker.own[o.first + i];
            in.add_all(baker.bounced[o.first + i]);
            const size_t at = o.page * page_texels + (o.y + i / o.width) * out->page_size + o.x + i % o.width;
            const float rgb[3] = { in.light.r, in.light.g, in.light.b };
            out->irradiance[at] = pack_rgb9e5(rgb);
            pack_direction(in, p.normal, &out->direction[at * 4]);
        }
}

void write_parts(const BakeScene &scene, const LightPoints &points, BakedLight *out) {
    out->meshes = points.charts;
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        const ObjectPoints &o = points.objects[i];
        if (!o.width) continue;
        LitPart part = scene.objects[i].identity;
        part.mesh = o.charts;
        part.source_triangles = (uint32_t)scene.shapes[scene.objects[i].shape].levels[0].triangle_count();
        part.uv_scale[0] = (float)o.width / points.page_size;
        part.uv_scale[1] = (float)o.height / points.page_size;
        part.uv_offset[0] = (float)o.x / points.page_size;
        part.uv_offset[1] = (float)o.y / points.page_size;
        part.page = o.page;
        out->parts.push_back(part);
    }
}

/* FNV-1a over plain values, field by field: padding must not count. */
struct Digest {
    uint64_t hash = 1469598103934665603ull;
    void bytes(const void *data, size_t size) {
        const uint8_t *p = static_cast<const uint8_t *>(data);
        for (size_t i = 0; i < size; ++i) hash = (hash ^ p[i]) * 1099511628211ull;
    }
    template <class T> void list(const std::vector<T> &v) { bytes(v.data(), v.size() * sizeof(T)); }
    template <class... T> void values(const T &...v) { (bytes(&v, sizeof(v)), ...); }
};

// The scene as one group sees it: only its lamps and glowing things, no sun or
// sky. group -1 is the rest, with both. Light adds up, so the sum of all of
// them is what one bake of everything would give.
BakeScene seen_by(const BakeScene &scene, int group) {
    BakeScene one = scene;
    one.lamps.clear();
    for (const BakeLamp &l : scene.lamps)
        if (l.group == group) one.lamps.push_back(l);
    for (BakeObject &o : one.objects)
        if (o.group != group) o.emission = Rgb{};
    if (group >= 0) {
        one.sun = Rgb{};
        one.sky = BakeSky{};
    }
    return one;
}

LightGroup bake_group(const BakeScene &scene, int group, const LightPoints &points) {
    const BakeScene one = seen_by(scene, group);
    const Tracer tracer(one, points);
    Baker baker(points, tracer);
    baker.run(one.settings);
    BakedLight alone;
    write_pages(baker, &alone);
    LightGroup made;
    made.name = scene.groups[group];
    for (const BakeLamp &l : one.lamps) made.power += std::max({ l.color.r, l.color.g, l.color.b });
    made.irradiance = std::move(alone.irradiance);
    made.probes = bake_probes(one, tracer, points, baker.leaving).values;
    return made;
}

} // namespace

uint64_t bake_key(const BakeScene &scene) {
    Digest d;
    d.values(BAKER_VERSION);
    for (const BakeShape &s : scene.shapes)
        for (const daimodel::TriMesh &m : s.levels) {
            d.list(m.pos);
            d.list(m.nrm);
            d.list(m.idx);
        }
    for (const BakeObject &o : scene.objects)
        d.values(o.shape, o.mapped, o.albedo, o.emission, o.identity.node, o.identity.part, o.identity.position,
                 o.identity.rotation);
    for (const BakeLamp &l : scene.lamps) {
        d.values(l.position, l.direction, l.color, l.range, l.spot, l.cos_inner, l.cos_outer, l.full);
        if (l.area) d.values(l.half_right, l.half_up);      // light baked before there were any stays fresh
    }
    const BakeSettings &s = scene.settings;
    d.values(scene.to_sun, scene.sun, scene.sky.above, scene.sky.below, s.texels_per_metre, s.samples, s.bounces,
             s.probe_spacing, scene.sky.dome.brightness, scene.sky.dome.turn);
    d.list(scene.sky.dome.rgb);
    for (const std::string &name : scene.groups) d.bytes(name.c_str(), name.size() + 1);
    if (!scene.groups.empty()) {    // scenes without groups keep the key they had
        for (const BakeLamp &l : scene.lamps) d.values(l.group);
        for (const BakeObject &o : scene.objects) d.values(o.group);
    }
    return d.hash ? d.hash : 1;
}

bool bake(const BakeScene &scene, BakedLight *out, BakeReport *report, std::string *error) {
    const auto start = std::chrono::steady_clock::now();
    *out = BakedLight();
    if (scene.groups.size() > DAI_LIGHT_GROUPS) {
        *error = "more than " + std::to_string(DAI_LIGHT_GROUPS) + " lamp groups (light.group, power.from)";
        return false;
    }
    LightPoints points;
    build_points(scene, &points);
    const BakeScene rest = scene.groups.empty() ? scene : seen_by(scene, -1);
    const Tracer tracer(rest, points);
    Baker baker(points, tracer);
    baker.run(scene.settings);
    write_pages(baker, out);
    write_parts(scene, points, out);
    out->probes = bake_probes(rest, tracer, points, baker.leaving);
    for (int g = 0; g < (int)scene.groups.size(); ++g) out->groups.push_back(bake_group(scene, g, points));
    out->key = bake_key(scene);
    out->settings = scene.settings;

    report->triangles = tracer.triangle_count();
    report->skipped = points.skipped;
    for (const ObjectPoints &o : points.objects) {
        report->texels += o.count();
        ++(o.width ? report->mapped : report->unmapped);
    }
    report->probes = out->probes.size();
    report->groups = (uint32_t)out->groups.size();
    report->seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return true;
}

} // namespace dailight

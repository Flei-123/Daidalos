#include "tracer.hpp"

#include <algorithm>

namespace dailight {

namespace {

const double FAR_AWAY = 1e6;
/* A bare bulb: large enough for a shadow with a soft edge. */
const double LAMP_RADIUS = 0.06;
const uint32_t LAMP_SAMPLES = 16, AREA_SAMPLES = 48, GLOW_SAMPLES = 48;
/* In half shadow every ray counts, or the soft edge falls apart into blotches. */
const uint32_t HALF_SHADOW_SAMPLES = 256;
/* Keeps a texel that touches a neon tube from blowing up. */
const double CLOSEST = 0.03;

daimodel::TriMesh world_mesh(const BakeScene &scene) {
    daimodel::TriMesh all;
    for (const BakeObject &o : scene.objects) {
        const daimodel::TriMesh &m = scene.shapes[o.shape].levels[0];
        const uint32_t base = (uint32_t)all.pos.size();
        for (const V3 &p : m.pos) all.pos.push_back(to_world(o.identity, p));
        for (uint32_t i : m.idx) all.idx.push_back(base + i);
    }
    return all;
}

/* The falloff of shaders/include/lighting.glsl, or map and lamps would differ. */
double falloff(const BakeLamp &l, double distance) {
    if (distance >= l.range) return 0;
    const double x = distance / l.range, window = 1 - x * x * x * x;
    return window * window / std::max(distance * distance, 0.01);
}

/* Share of the light that leaves in this direction. A patch of an area lamp
 * looks smaller from the side. */
double cone(const BakeLamp &l, V3 away) {
    if (l.area) return std::max(0.0, dot(away, l.direction));
    if (!l.spot) return 1;
    const double t = (dot(away, l.direction) - l.cos_outer) / std::max(l.cos_inner - l.cos_outer, 1e-4);
    const double held = std::min(1.0, std::max(0.0, t));
    return held * held;
}

V3 spot_on_lamp(const BakeLamp &l, double u, double v) {
    if (!l.area) return add(l.position, mul(sphere_direction(u, v), LAMP_RADIUS));
    return add(l.position, add(mul(l.half_right, 2 * u - 1), mul(l.half_up, 2 * v - 1)));
}

} // namespace

Tracer::Tracer(const BakeScene &scene, const LightPoints &points)
    : scene_(scene), points_(points), mesh_(world_mesh(scene)), bvh_(mesh_) {
    object_of_point_.resize(points.points.size());
    for (uint32_t i = 0; i < scene.objects.size(); ++i) {
        const size_t first = object_of_triangle_.size();
        const size_t triangles = scene.shapes[scene.objects[i].shape].levels[0].triangle_count();
        first_triangle_.push_back(first);
        object_of_triangle_.insert(object_of_triangle_.end(), triangles, i);
        const ObjectPoints &o = points.objects[i];
        std::fill_n(object_of_point_.begin() + o.first, o.width ? o.count() : triangles, i);
        add_emitters(scene.objects[i], first);
    }
}

void Tracer::add_emitters(const BakeObject &o, size_t first_triangle) {
    const float power = brightness(o.emission);
    if (power <= 0) return;
    const size_t count = scene_.shapes[o.shape].levels[0].triangle_count();
    for (size_t t = first_triangle; t < first_triangle + count; ++t) {
        Emitter e;
        e.a = mesh_.pos[mesh_.idx[t * 3]];
        e.ab = sub(mesh_.pos[mesh_.idx[t * 3 + 1]], e.a);
        e.ac = sub(mesh_.pos[mesh_.idx[t * 3 + 2]], e.a);
        const V3 n = cross(e.ab, e.ac);
        const double twice_area = length(n);
        if (twice_area < 1e-12) continue;
        e.normal = mul(n, 1 / twice_area);
        e.light = o.emission * (1 / power);
        glow_total_ += twice_area * 0.5 * power;
        e.until = glow_total_;
        emitters_.push_back(e);
    }
}

Tracer::EmitterSample Tracer::sample_emitter(double pick, double u, double v) const {
    const auto found = std::upper_bound(emitters_.begin(), emitters_.end(), pick * glow_total_,
                                        [](double value, const Emitter &e) { return value < e.until; });
    const Emitter &e = found == emitters_.end() ? emitters_.back() : *found;
    if (u + v > 1) { u = 1 - u; v = 1 - v; }
    return { add(e.a, add(mul(e.ab, u), mul(e.ac, v))), e.normal, e.light };
}

Arriving Tracer::lamp(const BakeLamp &l, const LightPoint &p, V3 from) const {
    Arriving in;
    const V3 way = sub(from, p.position);
    const double distance = std::max(length(way), 1e-4);
    const V3 dir = mul(way, 1 / distance);
    const double facing = dot(p.normal, dir);
    if (facing <= 0 || dot(p.face, dir) <= 0) return in;
    const double strength = falloff(l, distance) * cone(l, mul(dir, -1)) * facing;
    if (strength <= 1e-5 || bvh_.occluded(lifted(p), dir, distance)) return in;
    in.add_from(l.color * (float)strength, dir);
    return in;
}

Arriving Tracer::soft_lamp(const BakeLamp &l, const LightPoint &p, uint32_t seed) const {
    Arriving in;
    const double radius = l.area ? length(add(l.half_right, l.half_up)) : LAMP_RADIUS;
    if (length(sub(l.position, p.position)) > l.range + radius) return in;
    const Pattern pattern(seed);
    uint32_t rays = 0, arrived = 0;
    auto send = [&](uint32_t until) {
        for (; rays < until; ++rays) {
            double u, v;
            pattern.at(rays, &u, &v);
            const Arriving ray = lamp(l, p, spot_on_lamp(l, u, v));
            arrived += brightness(ray.light) > 0;
            in.add_all(ray);
        }
    };
    send(l.area ? AREA_SAMPLES : LAMP_SAMPLES);
    if (arrived && arrived < rays) send(HALF_SHADOW_SAMPLES);
    in.scale(1.0f / rays);
    return in;
}

Arriving Tracer::live_light(const LightPoint &p, uint32_t seed) const {
    Arriving in;
    const double facing = dot(p.normal, scene_.to_sun);
    if (brightness(scene_.sun) > 0 && facing > 0 && dot(p.face, scene_.to_sun) > 0 &&
        !bvh_.occluded(lifted(p), scene_.to_sun, FAR_AWAY))
        in.add_from(scene_.sun * (float)facing, scene_.to_sun);
    for (const BakeLamp &l : scene_.lamps)
        if (!l.full) in.add_all(l.area ? soft_lamp(l, p, seed) : lamp(l, p, l.position));
    return in;
}

Arriving Tracer::baked_light(const LightPoint &p, uint32_t seed) const {
    Arriving in;
    for (size_t i = 0; i < scene_.lamps.size(); ++i)
        if (scene_.lamps[i].full) in.add_all(soft_lamp(scene_.lamps[i], p, seed + (uint32_t)i * 7919u));
    if (emitters_.empty()) return in;

    Arriving glow;
    const Pattern pattern(seed ^ 0x5bd1e995u);
    for (uint32_t i = 0; i < GLOW_SAMPLES; ++i) {
        double u, v;
        pattern.at(i, &u, &v);
        const EmitterSample e = sample_emitter((i + pattern.shift_u) / GLOW_SAMPLES, u, v);
        const V3 way = sub(e.at, p.position);
        const double distance = std::max(length(way), 1e-4);
        const V3 dir = mul(way, 1 / distance);
        const double facing = dot(p.normal, dir), towards = -dot(e.normal, dir);
        if (facing <= 0 || towards <= 0 || dot(p.face, dir) <= 0) continue;
        if (bvh_.occluded(lifted(p), dir, distance - 2e-3)) continue;
        const double geometry = facing * towards / std::max(distance * distance, CLOSEST * CLOSEST);
        glow.add_from(e.light * (float)(geometry * glow_total_ / 3.141592653589793), dir);
    }
    glow.scale(1.0f / GLOW_SAMPLES);
    in.add_all(glow);
    return in;
}

Arriving Tracer::glow_in_air(V3 at, uint32_t seed) const {
    Arriving in;
    if (emitters_.empty()) return in;
    const Pattern pattern(seed ^ 0x5bd1e995u);
    for (uint32_t i = 0; i < GLOW_SAMPLES; ++i) {
        double u, v;
        pattern.at(i, &u, &v);
        const EmitterSample e = sample_emitter((i + pattern.shift_u) / GLOW_SAMPLES, u, v);
        const V3 way = sub(e.at, at);
        const double distance = std::max(length(way), 1e-4);
        const V3 dir = mul(way, 1 / distance);
        const double towards = -dot(e.normal, dir);
        if (towards <= 0 || bvh_.occluded(at, dir, distance - 2e-3)) continue;
        /* closer than a hand it would only blind the probe */
        const double solid_angle = towards * glow_total_ / std::max(distance * distance, 0.04);
        in.add_from(e.light * (float)(solid_angle / (4 * 3.141592653589793)), dir);
    }
    in.scale(1.0f / GLOW_SAMPLES);
    return in;
}

Glimpse Tracer::look(V3 from, V3 dir, const std::vector<Rgb> &leaving) const {
    daimodel::Hit hit;
    Glimpse seen;
    if (!bvh_.ray(from, dir, FAR_AWAY, &hit)) {
        seen.light = scene_.sky.radiance(dir);
        return seen;
    }
    const uint32_t *corner = &mesh_.idx[hit.triangle * 3];
    const V3 &a = mesh_.pos[corner[0]];
    const V3 normal = cross(sub(mesh_.pos[corner[1]], a), sub(mesh_.pos[corner[2]], a));
    if (dot(normal, dir) > 0) {
        seen.inside = true;
        return seen;
    }
    const uint32_t object = object_of_triangle_[hit.triangle];
    const size_t triangle = hit.triangle - first_triangle_[object];
    const ObjectPoints &o = points_.objects[object];
    if (!o.width) {
        seen.light = leaving[o.first + triangle];
        return seen;
    }
    const ChartedMesh::Level &chart = points_.charts[o.charts].levels[0];
    const double weight[3] = { 1 - hit.u - hit.v, hit.u, hit.v };
    double u = 0, v = 0;
    for (int k = 0; k < 3; ++k) {
        const uint32_t i = chart.idx[triangle * 3 + k];
        u += chart.uv[i * 2] * weight[k];
        v += chart.uv[i * 2 + 1] * weight[k];
    }
    const uint32_t x = std::min((uint32_t)std::max(u * o.width, 0.0), o.width - 1);
    const uint32_t y = std::min((uint32_t)std::max(v * o.height, 0.0), o.height - 1);
    seen.light = leaving[o.first + (size_t)y * o.width + x];
    return seen;
}

} // namespace dailight

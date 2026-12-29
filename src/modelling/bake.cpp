#include "bake.hpp"

#include "noise.hpp"

#include "dai_parallel.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const int kDilate = 8;           /* texels grown beyond each chart */
const uint32_t kNoTriangle = 0xffffffffu;
const double kGoldenAngle = 2.39996322972865332;

struct Texel {
    uint32_t triangle = kNoTriangle;
    float    b1 = 0, b2 = 0;
};

/* Texel centres inside each UV triangle, with a small overlap so that no
 * centre on a shared edge is lost to rounding. With `keep` a taken texel stays: the
 * back of a cloth shares its picture with the front, and only the front is in the light. */
void rasterise_triangle(const TriMesh &m, uint32_t t, int size, bool keep, std::vector<Texel> &out) {
    double x[3], y[3];
    for (int k = 0; k < 3; ++k) {
        const Uv &uv = m.uv[m.idx[t * 3 + k]];
        x[k] = uv[0] * size;
        y[k] = uv[1] * size;
    }
    const double det = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    if (std::fabs(det) < 1e-12) return;
    const int x0 = std::max(0, int(std::floor(std::min({ x[0], x[1], x[2] }))));
    const int x1 = std::min(size - 1, int(std::ceil(std::max({ x[0], x[1], x[2] }))));
    const int y0 = std::max(0, int(std::floor(std::min({ y[0], y[1], y[2] }))));
    const int y1 = std::min(size - 1, int(std::ceil(std::max({ y[0], y[1], y[2] }))));
    for (int j = y0; j <= y1; ++j)
        for (int i = x0; i <= x1; ++i) {
            const double px = i + 0.5 - x[0], py = j + 0.5 - y[0];
            const double b1 = (px * (y[2] - y[0]) - py * (x[2] - x[0])) / det;
            const double b2 = (py * (x[1] - x[0]) - px * (y[1] - y[0])) / det;
            if (b1 < -1e-4 || b2 < -1e-4 || b1 + b2 > 1 + 1e-4) continue;
            Texel &texel = out[size_t(j) * size + i];
            if (!keep || texel.triangle == kNoTriangle) texel = Texel{ t, float(b1), float(b2) };
        }
}

/* The tangent frame the sampler of a glTF normal map assumes: x along +u,
 * y against +v (up in the image). */
struct Frame {
    V3 tu, tv;
    double texel = 0.001;   /* world size of one texel on this triangle */
};

Frame frame_of(const TriMesh &m, uint32_t t, int size) {
    const uint32_t a = m.idx[t * 3], b = m.idx[t * 3 + 1], c = m.idx[t * 3 + 2];
    const V3 e1 = sub(m.pos[b], m.pos[a]), e2 = sub(m.pos[c], m.pos[a]);
    const double du1 = m.uv[b][0] - m.uv[a][0], dv1 = m.uv[b][1] - m.uv[a][1];
    const double du2 = m.uv[c][0] - m.uv[a][0], dv2 = m.uv[c][1] - m.uv[a][1];
    const double det = du1 * dv2 - du2 * dv1;
    Frame f;
    if (std::fabs(det) < 1e-18) { f.tu = v3(1, 0, 0); f.tv = v3(0, 1, 0); return f; }
    f.tu = normalise(mul(sub(mul(e1, dv2), mul(e2, dv1)), 1 / det));
    f.tv = normalise(mul(sub(mul(e2, du1), mul(e1, du2)), -1 / det));
    f.texel = std::sqrt(length(cross(e1, e2)) / std::fabs(det)) / size;
    return f;
}

V3 interpolate(const std::vector<V3> &values, const uint32_t *tri, double b1, double b2) {
    return add(mul(values[tri[0]], 1 - b1 - b2), add(mul(values[tri[1]], b1), mul(values[tri[2]], b2)));
}

/* The fine surface belonging to a low poly point: the nearest one that faces
 * the same way, so the two sides of a thin wing never swap. */
void find_high(const Bvh &high, V3 p, V3 n, double reach, V3 *hp, V3 *hn) {
    *hp = p;
    *hn = n;
    Hit best;
    bool found = high.closest(p, reach, &best);
    auto normal_at = [&](const Hit &h) {
        return normalise(interpolate(high.mesh().nrm, &high.mesh().idx[h.triangle * 3], h.u, h.v));
    };
    if (!found || dot(normal_at(best), n) < 0.2) {
        Hit out_hit, in_hit;
        const bool a = high.ray(p, n, reach, &out_hit) && dot(normal_at(out_hit), n) > 0.2;
        const bool b = high.ray(p, mul(n, -1), reach, &in_hit) && dot(normal_at(in_hit), n) > 0.2;
        if (a && (!b || out_hit.t <= in_hit.t)) { best = out_hit; found = true; }
        else if (b) { best = in_hit; found = true; }
    }
    if (!found) return;
    *hp = best.point;
    *hn = normal_at(best);
}

V3 bumped_normal(const Material &m, V3 p, V3 n, double eps, double height, double strength, const Place *place) {
    const V3 t1 = normalise(cross(std::fabs(n.y) > 0.9 ? v3(1, 0, 0) : v3(0, 1, 0), n));
    const V3 t2 = cross(n, t1);
    double d1 = (evaluate(m, add(p, mul(t1, eps)), n, eps, place).height - height) / eps;
    double d2 = (evaluate(m, add(p, mul(t2, eps)), n, eps, place).height - height) / eps;
    d1 = std::max(-2.5, std::min(2.5, d1 * strength));
    d2 = std::max(-2.5, std::min(2.5, d2 * strength));
    return normalise(sub(n, add(mul(t1, d1), mul(t2, d2))));
}

/* Cosine weighted hemisphere rays, rotated per texel so banding turns into
 * noise. */
double occlusion(const Bvh &bvh, V3 p, V3 n, double radius, int rays, uint32_t seed) {
    const V3 t1 = normalise(cross(std::fabs(n.y) > 0.9 ? v3(1, 0, 0) : v3(0, 1, 0), n));
    const V3 t2 = cross(n, t1);
    const V3 origin = add(p, mul(n, radius * 0.02));
    const double turn = hash01(seed) * 6.28318530717958647692;
    int blocked = 0;
    for (int i = 0; i < rays; ++i) {
        const double r = std::sqrt((i + 0.5) / rays), a = i * kGoldenAngle + turn;
        const V3 d = add(add(mul(t1, r * std::cos(a)), mul(t2, r * std::sin(a))), mul(n, std::sqrt(1 - r * r)));
        if (bvh.occluded(origin, d, radius)) ++blocked;
    }
    return 1.0 - double(blocked) / rays;
}

uint8_t to_byte(double v) { return uint8_t(std::max(0.0, std::min(1.0, v)) * 255.0 + 0.5); }

void put(std::vector<uint8_t> &image, size_t texel, double r, double g, double b) {
    image[texel * 4] = to_byte(r);
    image[texel * 4 + 1] = to_byte(g);
    image[texel * 4 + 2] = to_byte(b);
    image[texel * 4 + 3] = 255;
}

struct Shader {
    const BakeInput &in;
    const std::vector<Texel> &texels;
    Maps &maps;
    double radius;     /* ambient occlusion reach */

    /* What lies at a texel: a point of the fine surface, or of the picture it wears. */
    struct Ground {
        V3     p, n;               /* of the fine surface */
        Sample below;              /* what the layers lie on */
        V3     grain = v3(0, 0, 1);    /* the picture's own normal, tangent space */
        double alpha = 1;
    };

    Ground ground(const BakeSource &src, const Texel &tx, V3 p, V3 n) const {
        Ground g{ p, n, Sample{}, v3(0, 0, 1), 1 };
        const Material &m = *src.material;
        if (m.worn()) {
            const uint32_t *tri = &in.low->idx[tx.triangle * 3];
            Uv uv;
            for (size_t k = 0; k < 2; ++k)
                uv[k] = in.low->uv[tri[0]][k] * (1 - tx.b1 - tx.b2) + in.low->uv[tri[1]][k] * tx.b1 + in.low->uv[tri[2]][k] * tx.b2;
            g.below = look_up(m, uv, &g.grain, &g.alpha);
            return g;
        }
        find_high(*src.high, p, n, radius * 0.5, &g.p, &g.n);
        g.below.color = m.color;
        g.below.roughness = m.roughness;
        g.below.metallic = m.metallic;
        return g;
    }

    /* `detail` as x*tu + y*tv + z*n (Cramer's rule) */
    static V3 in_frame(const Frame &f, V3 n, V3 detail) {
        const double det = dot(f.tu, cross(f.tv, n));
        if (std::fabs(det) <= 1e-9) return v3(0, 0, 1);
        return v3(dot(detail, cross(f.tv, n)) / det, dot(f.tu, cross(detail, n)) / det, dot(f.tu, cross(f.tv, detail)) / det);
    }

    void shade(size_t index) const {
        const Texel &tx = texels[index];
        if (tx.triangle == kNoTriangle) return;
        const TriMesh &low = *in.low;
        const uint32_t *tri = &low.idx[tx.triangle * 3];
        const BakeSource &src = (*in.sources)[(*in.source_of)[tx.triangle]];
        const V3 p = interpolate(low.pos, tri, tx.b1, tx.b2);
        const V3 n = normalise(interpolate(low.nrm, tri, tx.b1, tx.b2));
        const Frame f = frame_of(low, tx.triangle, in.size);
        const Ground g = ground(src, tx, p, n);
        const double texel = std::max(f.texel, 1e-4);
        Place here;
        const Place *place = nullptr;
        if (in.form && src.material->wants_form()) { here = in.form->at(g.p, g.n); place = &here; }
        const Sample s = evaluate(*src.material, g.below, g.p, g.n, texel, place);
        V3 t = v3(0, 0, 1);
        if (!src.material->layers.empty())
            t = in_frame(f, n, bumped_normal(*src.material, g.p, g.n, texel, s.height, in.normal_strength, place));
        else if (!src.material->worn()) t = in_frame(f, n, g.n);
        const V3 ts = normalise(v3(t.x + g.grain.x, t.y + g.grain.y, std::max(t.z * g.grain.z, 0.1)));
        const double ao = in.ao_rays > 0 && in.occluders
                              ? occlusion(*in.occluders, p, n, radius, in.ao_rays, uint32_t(index))
                              : 1.0;
        put(maps.base, index, s.color.x, s.color.y, s.color.z);
        maps.base[index * 4 + 3] = to_byte(g.alpha);
        put(maps.orm, index, ao * s.occlusion, s.roughness, s.metallic);
        maps.orm[index * 4 + 3] = to_byte(s.charred);
        if (!maps.emissive.empty()) put(maps.emissive, index, s.emissive.x, s.emissive.y, s.emissive.z);
        put(maps.normal, index, ts.x * 0.5 + 0.5, ts.y * 0.5 + 0.5, ts.z * 0.5 + 0.5);
    }
};

} // namespace

void dilate(Maps &maps, std::vector<uint8_t> &covered, int rounds) {
    const int size = maps.size;
    std::vector<uint8_t> *images[] = { &maps.base, &maps.orm, &maps.normal, &maps.emissive };
    for (int round = 0; round < rounds; ++round) {
        std::vector<uint8_t> next = covered;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                const size_t at = size_t(y) * size + x;
                if (covered[at]) continue;
                const int nx[4] = { x - 1, x + 1, x, x }, ny[4] = { y, y, y - 1, y + 1 };
                for (int k = 0; k < 4; ++k) {
                    if (nx[k] < 0 || ny[k] < 0 || nx[k] >= size || ny[k] >= size) continue;
                    const size_t from = size_t(ny[k]) * size + nx[k];
                    if (!covered[from]) continue;
                    for (auto *img : images)
                        if (!img->empty()) std::copy_n(img->begin() + from * 4, 4, img->begin() + at * 4);
                    next[at] = 1;
                    break;
                }
            }
        covered = next;
    }
}

Maps bake(const BakeInput &in) {
    Maps maps;
    maps.size = in.size;
    const size_t count = size_t(in.size) * in.size;
    maps.base.assign(count * 4, 128);
    maps.orm.assign(count * 4, 255);
    maps.normal.assign(count * 4, 128);
    for (const BakeSource &source : *in.sources)
        if (source.material->glows()) maps.emissive.assign(count * 4, 0);
    for (size_t i = 0; i < count; ++i) maps.normal[i * 4 + 2] = 255;
    std::vector<Texel> texels(count);
    for (uint32_t t = 0; t < in.low->triangle_count(); ++t)
        rasterise_triangle(*in.low, t, in.size, (*in.sources)[(*in.source_of)[t]].material->worn(), texels);
    V3 lo, hi;
    bounds(*in.low, &lo, &hi);
    const Shader shader{ in, texels, maps, length(sub(hi, lo)) * 0.08 };
    daipar::for_rows(in.size, [&](int y) {
        for (int x = 0; x < in.size; ++x) shader.shade(size_t(y) * in.size + x);
    });
    std::vector<uint8_t> covered(count);
    for (size_t i = 0; i < count; ++i) covered[i] = texels[i].triangle != kNoTriangle;
    /* mip levels must never sample the background */
    dilate(maps, covered, kDilate);
    return maps;
}

} // namespace daimodel

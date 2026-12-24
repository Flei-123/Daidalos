#include "smoothing.hpp"

#include "../../dai_parallel.hpp"

#include <algorithm>

namespace dailight {

namespace {

const float KERNEL[3] = { 0.375f, 0.25f, 0.0625f };
/* Two texels count as alike within this share of their brightness. */
const float TOLERANCE = 0.2f;

float falling(double x) {                   /* a bell without exp(), 1 at 0 */
    const double q = 1 / (1 + x * x);
    return (float)(q * q);
}

/* How much `b` may contribute to `a`: nothing across a corner or a step. */
float likeness(const LightPoint &a, const LightPoint &b, double texel) {
    const V3 apart = sub(b.position, a.position);
    const double facing = dot(a.normal, b.normal), lift = std::fabs(dot(a.face, apart));
    if (facing < 0.7) return 0;
    return (float)(facing * facing) * falling(lift / (0.25 * texel)) * falling(length(apart) / (6 * texel));
}

/* The size of a texel in metres, from two neighbours of the object. */
double texel_size(const ObjectPoints &o, const LightPoint *points) {
    double smallest = 1e30;
    for (size_t i = 0; i + 1 < o.count(); ++i) {
        const LightPoint &a = points[i], &b = points[i + 1];
        if ((i + 1) % o.width == 0 || a.distance > 0 || b.distance > 0) continue;
        const double d = length(sub(a.position, b.position));
        if (d > 1e-6) smallest = std::min(smallest, d);
    }
    return smallest < 1e29 ? smallest : 0.1;
}

/* Runs `each(texel index within the object, neighbour index, dx, dy)`. */
template <class Each> void around(const ObjectPoints &o, int x, int y, int step, int radius, const Each &each) {
    for (int dy = -radius; dy <= radius; ++dy)
        for (int dx = -radius; dx <= radius; ++dx) {
            const int nx = x + dx * step, ny = y + dy * step;
            if (nx < 0 || ny < 0 || nx >= (int)o.width || ny >= (int)o.height) continue;
            each((size_t)ny * o.width + nx, std::abs(dx), std::abs(dy));
        }
}

void smooth_pass(const ObjectPoints &o, const LightPoint *points, double texel, int step, Arriving *light) {
    const std::vector<Arriving> before(light, light + o.count());
    daipar::for_rows((int)o.height, [&](int y) {
        for (int x = 0; x < (int)o.width; ++x) {
            const size_t at = (size_t)y * o.width + x;
            if (!points[at].used()) continue;
            const float own = brightness(before[at].light);
            Arriving sum;
            float total = 0;
            around(o, x, y, step, 2, [&](size_t n, int dx, int dy) {
                if (!points[n].used()) return;
                const float other = brightness(before[n].light);
                float w = KERNEL[dx] * KERNEL[dy];
                if (n != at)
                    w *= likeness(points[at], points[n], texel) *
                         falling((own - other) / (TOLERANCE * (own + other) + 1e-4f));
                Arriving part = before[n];
                part.scale(w);
                sum.add_all(part);
                total += w;
            });
            sum.scale(1 / total);
            light[at] = sum;
        }
    });
}

} // namespace

void fill_buried(const LightPoints &points, const std::vector<uint8_t> &buried, std::vector<Arriving> *light) {
    for (const ObjectPoints &o : points.objects) {
        if (!o.width) continue;
        const LightPoint *p = points.points.data() + o.first;
        Arriving *l = light->data() + o.first;
        std::vector<uint8_t> bad(buried.begin() + o.first, buried.begin() + o.first + o.count());
        for (bool changed = true; changed;) {
            changed = false;
            const std::vector<uint8_t> was = bad;
            for (size_t at = 0; at < o.count(); ++at) {
                if (!was[at] || !p[at].used()) continue;
                Arriving sum;
                float count = 0;
                around(o, (int)(at % o.width), (int)(at / o.width), 1, 1, [&](size_t n, int, int) {
                    if (was[n] || !p[n].used() || dot(p[n].normal, p[at].normal) < 0.7) return;
                    sum.add_all(l[n]);
                    ++count;
                });
                if (!count) continue;
                sum.scale(1 / count);
                l[at] = sum;
                bad[at] = 0;
                changed = true;
            }
        }
    }
}

void smooth(const LightPoints &points, int passes, std::vector<Arriving> *light) {
    for (const ObjectPoints &o : points.objects) {
        if (!o.width) continue;
        const LightPoint *p = points.points.data() + o.first;
        const double texel = texel_size(o, p);
        for (int pass = 0; pass < passes; ++pass)
            smooth_pass(o, p, texel, 1 << pass, light->data() + o.first);
    }
}

} // namespace dailight

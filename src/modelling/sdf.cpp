#include "sdf.hpp"

#include <cmath>

namespace daimodel {

namespace {

double capsule_distance(V3 p, const SdfNode &n) {
    /* round cone (two spheres and the tangent hull), after I. Quilez */
    const V3 ba = sub(n.b, n.a), pa = sub(p, n.a);
    const double l2 = dot(ba, ba);
    if (l2 < 1e-12) return length(pa) - std::fmax(n.ra, n.rb);
    const double rr = n.ra - n.rb, a2 = l2 - rr * rr, il2 = 1.0 / l2;
    const double y = dot(pa, ba), z = y - l2;
    const V3 perp = sub(mul(pa, l2), mul(ba, y));
    const double x2 = dot(perp, perp), y2 = y * y * l2, z2 = z * z * l2;
    const double k = (rr < 0 ? -1.0 : 1.0) * rr * rr * x2;
    if ((z < 0 ? -1.0 : 1.0) * a2 * z2 > k) return std::sqrt(x2 + z2) * il2 - n.rb;
    if ((y < 0 ? -1.0 : 1.0) * a2 * y2 < k) return std::sqrt(x2 + y2) * il2 - n.ra;
    return (std::sqrt(x2 * a2 * il2) + y * rr) * il2 - n.ra;
}

/* Flat ends, with an edge rounded by rb. */
double cylinder_distance(V3 p, const SdfNode &n) {
    const V3 axis = sub(n.b, n.a), dir = normalise(axis), q = sub(p, n.a);
    const double along = dot(q, dir), out = length(sub(q, mul(dir, along)));
    const double dr = out - n.ra + n.rb, da = std::fmax(-along, along - length(axis)) + n.rb;
    return std::hypot(std::fmax(dr, 0), std::fmax(da, 0)) + std::fmin(std::fmax(dr, da), 0.0) - n.rb;
}

/* A muscle's belly: thickest in the middle, running out at both ends. */
double spindle_distance(V3 p, const SdfNode &n) {
    const V3 axis = sub(n.b, n.a), q = sub(p, n.a);
    const double l2 = std::fmax(dot(axis, axis), 1e-12);
    const double t = std::fmax(0.0, std::fmin(1.0, dot(q, axis) / l2)), s = 2 * t - 1;
    return length(sub(q, mul(axis, t))) - n.ra * std::fmax(0.0, 1 - s * s);
}

/* Query point in the node's own frame: the inverse of rotate_euler. */
V3 local(V3 p, const SdfNode &n) {
    const V3 q = sub(p, n.a);
    if (n.rotate.x == 0 && n.rotate.y == 0 && n.rotate.z == 0) return q;
    const V3 z = rotate_euler(q, v3(0, 0, -n.rotate.z));
    const V3 y = rotate_euler(z, v3(0, -n.rotate.y, 0));
    return rotate_euler(y, v3(-n.rotate.x, 0, 0));
}

double node_distance(V3 p, const SdfNode &n) {
    if (n.twin) p.x = -p.x;
    switch (n.kind) {
    case SdfKind::Sphere: return length(sub(p, n.a)) - n.ra;
    case SdfKind::Capsule: return capsule_distance(p, n);
    case SdfKind::Cylinder: return cylinder_distance(p, n);
    case SdfKind::Spindle: return spindle_distance(p, n);
    case SdfKind::Hull: return n.hull->distance(p);
    case SdfKind::Ellipsoid: {
        const V3 q = local(p, n);
        const double k0 = length(v3(q.x / n.radii.x, q.y / n.radii.y, q.z / n.radii.z));
        const double k1 = length(v3(q.x / (n.radii.x * n.radii.x), q.y / (n.radii.y * n.radii.y),
                                    q.z / (n.radii.z * n.radii.z)));
        return k1 > 1e-12 ? k0 * (k0 - 1.0) / k1 : -std::fmin(n.radii.x, std::fmin(n.radii.y, n.radii.z));
    }
    case SdfKind::Box: {
        const V3 q = local(p, n);
        const V3 d = v3(std::fabs(q.x) - n.radii.x + n.ra, std::fabs(q.y) - n.radii.y + n.ra,
                        std::fabs(q.z) - n.radii.z + n.ra);
        const V3 o = v3(std::fmax(d.x, 0), std::fmax(d.y, 0), std::fmax(d.z, 0));
        return length(o) + std::fmin(std::fmax(d.x, std::fmax(d.y, d.z)), 0.0) - n.ra;
    }
    }
    return 1e9;
}

double smooth_min(double a, double b, double k) {
    if (k <= 0) return std::fmin(a, b);
    const double h = std::fmax(k - std::fabs(a - b), 0.0) / k;
    return std::fmin(a, b) - h * h * k * 0.25;
}

double combine(double acc, double d, const SdfNode &n) {
    switch (n.op) {
    case SdfOp::Union: return smooth_min(acc, d, n.smooth);
    case SdfOp::Subtract: return -smooth_min(-acc, d, n.smooth);
    case SdfOp::Intersect: return -smooth_min(-acc, -d, n.smooth);
    }
    return acc;
}

/* A hull costs a walk around its outline: skip it where combine() would only
 * hand `acc` back. */
bool out_of_reach(double acc, V3 p, const SdfNode &n) {
    if (!n.hull || n.op == SdfOp::Intersect) return false;
    if (n.twin) p.x = -p.x;
    return n.hull->box_distance(p) > (n.op == SdfOp::Union ? acc : -acc) + n.smooth;
}

} // namespace

double Field::eval(V3 p) const {
    double acc = 1e9;
    for (const SdfNode &n : nodes)
        if (!out_of_reach(acc, p, n)) acc = combine(acc, node_distance(p, n), n);
    return offset ? acc - offset(p) : acc;
}

V3 Field::gradient(V3 p) const {
    const double e = 1e-4;
    /* tetrahedral differences: four evaluations instead of six */
    const V3 k[4] = { v3(1, -1, -1), v3(-1, -1, 1), v3(-1, 1, -1), v3(1, 1, 1) };
    V3 g = v3(0, 0, 0);
    for (const V3 &d : k) g = add(g, mul(d, eval(add(p, mul(d, e)))));
    return normalise(g);
}

void Field::bounds(V3 *lo, V3 *hi) const {
    V3 a = v3(1e30, 1e30, 1e30), b = v3(-1e30, -1e30, -1e30);
    bool twin = false;
    auto grow = [&](V3 c, V3 r) {
        if (twin) c.x = -c.x;
        a = v3(std::fmin(a.x, c.x - r.x), std::fmin(a.y, c.y - r.y), std::fmin(a.z, c.z - r.z));
        b = v3(std::fmax(b.x, c.x + r.x), std::fmax(b.y, c.y + r.y), std::fmax(b.z, c.z + r.z));
    };
    for (const SdfNode &n : nodes) {
        if (n.op != SdfOp::Union) continue;
        const double pad = n.smooth * 0.5;
        twin = n.twin;
        switch (n.kind) {
        case SdfKind::Sphere: grow(n.a, v3(n.ra + pad, n.ra + pad, n.ra + pad)); break;
        case SdfKind::Hull: {
            V3 lo, hi;
            n.hull->bounds(&lo, &hi);
            grow(lerp(lo, hi, 0.5), add(mul(sub(hi, lo), 0.5), v3(pad, pad, pad)));
            break;
        }
        case SdfKind::Cylinder:
        case SdfKind::Spindle:
            grow(n.a, v3(n.ra + pad, n.ra + pad, n.ra + pad));
            grow(n.b, v3(n.ra + pad, n.ra + pad, n.ra + pad));
            break;
        case SdfKind::Capsule:
            grow(n.a, v3(n.ra + pad, n.ra + pad, n.ra + pad));
            grow(n.b, v3(n.rb + pad, n.rb + pad, n.rb + pad));
            break;
        case SdfKind::Ellipsoid:
        case SdfKind::Box: {
            /* a turned box reaches as far as its diagonal */
            const bool turned = n.rotate.x != 0 || n.rotate.y != 0 || n.rotate.z != 0;
            const double reach = length(n.radii) + pad;
            grow(n.a, turned ? v3(reach, reach, reach) : add(n.radii, v3(pad, pad, pad)));
            break;
        }
        }
    }
    const V3 reach = v3(offset_reach, offset_reach, offset_reach);
    *lo = sub(a, reach);
    *hi = add(b, reach);
}

} // namespace daimodel

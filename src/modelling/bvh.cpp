#include "bvh.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const uint32_t kLeaf = 4;

bool hit_box(V3 lo, V3 hi, V3 o, V3 inv, double max_t) {
    double t0 = 0, t1 = max_t;
    const double l[3] = { (lo.x - o.x) * inv.x, (lo.y - o.y) * inv.y, (lo.z - o.z) * inv.z };
    const double h[3] = { (hi.x - o.x) * inv.x, (hi.y - o.y) * inv.y, (hi.z - o.z) * inv.z };
    for (int a = 0; a < 3; ++a) {
        t0 = std::max(t0, std::min(l[a], h[a]));
        t1 = std::min(t1, std::max(l[a], h[a]));
    }
    return t0 <= t1;
}

double box_distance(V3 lo, V3 hi, V3 p) {
    const double x = std::max({ lo.x - p.x, 0.0, p.x - hi.x });
    const double y = std::max({ lo.y - p.y, 0.0, p.y - hi.y });
    const double z = std::max({ lo.z - p.z, 0.0, p.z - hi.z });
    return std::sqrt(x * x + y * y + z * z);
}

bool hit_triangle(V3 o, V3 d, V3 a, V3 b, V3 c, double max_t, Hit *h) {
    const V3 e1 = sub(b, a), e2 = sub(c, a), p = cross(d, e2);
    const double det = dot(e1, p);
    if (std::fabs(det) < 1e-14) return false;
    const double inv = 1.0 / det;
    const V3 s = sub(o, a), q = cross(s, e1);
    const double u = dot(s, p) * inv, v = dot(d, q) * inv, t = dot(e2, q) * inv;
    /* a hair of tolerance: rays along shared edges must not slip through */
    if (u < -1e-9 || v < -1e-9 || u + v > 1 + 1e-9 || t <= 1e-9 || t >= max_t) return false;
    h->t = t;
    h->u = u;
    h->v = v;
    return true;
}

/* Closest point on a triangle (Ericson, Real-Time Collision Detection 5.1.5). */
void closest_on_triangle(V3 p, V3 a, V3 b, V3 c, double *u, double *v) {
    const V3 ab = sub(b, a), ac = sub(c, a), ap = sub(p, a);
    const double d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) { *u = 0; *v = 0; return; }
    const V3 bp = sub(p, b);
    const double d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) { *u = 1; *v = 0; return; }
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) { *u = d1 / (d1 - d3); *v = 0; return; }
    const V3 cp = sub(p, c);
    const double d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) { *u = 0; *v = 1; return; }
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) { *u = 0; *v = d2 / (d2 - d6); return; }
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
        const double w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        *u = 1 - w;
        *v = w;
        return;
    }
    const double denom = 1.0 / (va + vb + vc);
    *u = vb * denom;
    *v = vc * denom;
}

} // namespace

Bvh::Bvh(const TriMesh &mesh) : mesh_(mesh) {
    const uint32_t count = static_cast<uint32_t>(mesh.triangle_count());
    order_.resize(count);
    centre_.resize(count);
    for (uint32_t t = 0; t < count; ++t) {
        order_[t] = t;
        V3 sum = add(add(mesh.pos[mesh.idx[t * 3]], mesh.pos[mesh.idx[t * 3 + 1]]), mesh.pos[mesh.idx[t * 3 + 2]]);
        centre_[t] = mul(sum, 1.0 / 3);
    }
    if (count) build(0, count);
}

uint32_t Bvh::build(uint32_t begin, uint32_t end) {
    Node node;
    node.lo = v3(1e30, 1e30, 1e30);
    node.hi = v3(-1e30, -1e30, -1e30);
    V3 clo = node.lo, chi = node.hi;
    for (uint32_t i = begin; i < end; ++i) {
        const uint32_t t = order_[i];
        for (int k = 0; k < 3; ++k) {
            const V3 &p = mesh_.pos[mesh_.idx[t * 3 + k]];
            node.lo = v3(std::min(node.lo.x, p.x), std::min(node.lo.y, p.y), std::min(node.lo.z, p.z));
            node.hi = v3(std::max(node.hi.x, p.x), std::max(node.hi.y, p.y), std::max(node.hi.z, p.z));
        }
        const V3 &c = centre_[t];
        clo = v3(std::min(clo.x, c.x), std::min(clo.y, c.y), std::min(clo.z, c.z));
        chi = v3(std::max(chi.x, c.x), std::max(chi.y, c.y), std::max(chi.z, c.z));
    }
    const uint32_t id = static_cast<uint32_t>(nodes_.size());
    nodes_.push_back(node);
    if (end - begin <= kLeaf) {
        nodes_[id].first = begin;
        nodes_[id].count = end - begin;
        return id;
    }
    const V3 ext = sub(chi, clo);
    const int axis = ext.x > ext.y ? (ext.x > ext.z ? 0 : 2) : (ext.y > ext.z ? 1 : 2);
    auto key = [this, axis](uint32_t t) {
        const V3 &c = centre_[t];
        return axis == 0 ? c.x : axis == 1 ? c.y : c.z;
    };
    const uint32_t mid = (begin + end) / 2;
    std::nth_element(order_.begin() + begin, order_.begin() + mid, order_.begin() + end,
                     [&](uint32_t a, uint32_t b) { return key(a) != key(b) ? key(a) < key(b) : a < b; });
    const uint32_t left = build(begin, mid), right = build(mid, end);
    nodes_[id].first = left;
    nodes_[id].right = right;
    return id;
}

/* Depth first over the tree; `visit` returns false to prune a node. */
template <class Visit> void Bvh::traverse(Visit &&visit) const {
    if (nodes_.empty()) return;
    uint32_t stack[96];
    int top = 0;
    stack[top++] = 0;
    while (top) {
        const Node &n = nodes_[stack[--top]];
        if (!visit(n)) continue;
        if (n.count) continue;
        stack[top++] = n.right;
        stack[top++] = n.first;
    }
}

bool Bvh::ray(V3 origin, V3 dir, double max_t, Hit *hit) const {
    const V3 inv = v3(1.0 / dir.x, 1.0 / dir.y, 1.0 / dir.z);
    double best = max_t;
    bool found = false;
    traverse([&](const Node &n) {
        if (!hit_box(n.lo, n.hi, origin, inv, best)) return false;
        for (uint32_t i = 0; i < n.count; ++i) {
            const uint32_t t = order_[n.first + i];
            Hit h;
            if (!hit_triangle(origin, dir, mesh_.pos[mesh_.idx[t * 3]], mesh_.pos[mesh_.idx[t * 3 + 1]],
                              mesh_.pos[mesh_.idx[t * 3 + 2]], best, &h))
                continue;
            h.triangle = t;
            best = h.t;
            h.point = add(origin, mul(dir, h.t));
            *hit = h;
            found = true;
        }
        return true;
    });
    return found;
}

bool Bvh::occluded(V3 origin, V3 dir, double max_t) const {
    const V3 inv = v3(1.0 / dir.x, 1.0 / dir.y, 1.0 / dir.z);
    bool found = false;
    traverse([&](const Node &n) {
        if (found || !hit_box(n.lo, n.hi, origin, inv, max_t)) return false;
        for (uint32_t i = 0; i < n.count && !found; ++i) {
            const uint32_t t = order_[n.first + i];
            Hit h;
            found = hit_triangle(origin, dir, mesh_.pos[mesh_.idx[t * 3]], mesh_.pos[mesh_.idx[t * 3 + 1]],
                                 mesh_.pos[mesh_.idx[t * 3 + 2]], max_t, &h);
        }
        return !found;
    });
    return found;
}

double Bvh::way_out(V3 origin, V3 dir, double max_t) const {
    const int most_surfaces = 64;
    const double past = 1e-5;          // so the surface just left is not hit again
    double gone = 0;
    Hit hit;
    for (int i = 0; i < most_surfaces && ray(add(origin, mul(dir, gone + past)), dir, max_t - gone, &hit); ++i)
        gone += hit.t + past;
    return gone;
}

template <class Accept> bool Bvh::closest_of(V3 p, double max_distance, Accept &&accept, Hit *hit) const {
    double best = max_distance;
    bool found = false;
    traverse([&](const Node &n) {
        if (box_distance(n.lo, n.hi, p) > best) return false;
        for (uint32_t i = 0; i < n.count; ++i) {
            const uint32_t t = order_[n.first + i];
            const V3 &a = mesh_.pos[mesh_.idx[t * 3]], &b = mesh_.pos[mesh_.idx[t * 3 + 1]],
                     &c = mesh_.pos[mesh_.idx[t * 3 + 2]];
            double u, v;
            closest_on_triangle(p, a, b, c, &u, &v);
            const V3 q = add(a, add(mul(sub(b, a), u), mul(sub(c, a), v)));
            const double d = length(sub(q, p));
            if (d > best) continue;
            const Hit candidate{ d, t, u, v, q };
            if (!accept(candidate)) continue;
            best = d;
            *hit = candidate;
            found = true;
        }
        return true;
    });
    return found;
}

bool Bvh::closest(V3 p, double max_distance, Hit *hit) const {
    return closest_of(p, max_distance, [](const Hit &) { return true; }, hit);
}

bool Bvh::closest(V3 p, double max_distance, const std::function<bool(const Hit &)> &accept, Hit *hit) const {
    return closest_of(p, max_distance, accept, hit);
}

} // namespace daimodel

#include "layers.hpp"

#include "modelling/flat.hpp"

namespace daicad {
namespace {

const double FLAT = 1e-7;

void push(Body &out, std::vector<V3> points, int tag) {
    std::vector<V3> kept;
    for (const V3 &p : points)
        if (kept.empty() || length(sub(p, kept.back())) > LINEAR_TOL) kept.push_back(p);
    while (kept.size() > 1 && length(sub(kept.front(), kept.back())) <= LINEAR_TOL) kept.pop_back();
    if (kept.size() < 3) return;
    daiblock::Poly poly = daiblock::make_poly(kept);
    if (length(poly.normal) < 0.5) return;
    for (const V3 &p : kept)
        if (std::fabs(dot(sub(p, kept[0]), poly.normal)) > FLAT) {       /* warped: two halves */
            push(out, { kept[0], kept[1], kept[2] }, tag);
            kept.erase(kept.begin() + 1);
            push(out, kept, tag);
            return;
        }
    poly.tag = tag;
    out.polys.push_back(poly);
}

bool cap_faces(const Rings &rings, const std::vector<std::vector<P2>> &flat, bool reversed, int tag,
               Body &out, std::string *error) {
    std::vector<std::vector<daimodel::Point>> shapes;
    std::vector<V3> points;
    for (size_t loop = 0; loop < flat.size(); ++loop) {
        std::vector<daimodel::Point> ring;
        for (size_t i = 0; i < flat[loop].size(); ++i) {
            const P2 p = flat[loop][i];
            /* A fillet can shrink an arc to a point; the triangulation wants it once. */
            if (!ring.empty() && std::hypot(p.x - ring.back().x, p.y - ring.back().y) <= LINEAR_TOL) continue;
            ring.push_back({ p.x, p.y });
            points.push_back(rings[loop][i]);
        }
        if (ring.size() > 1 && std::hypot(ring.front().x - ring.back().x, ring.front().y - ring.back().y) <= LINEAR_TOL) {
            ring.pop_back();
            points.pop_back();
        }
        shapes.push_back(ring);
    }
    const std::vector<uint32_t> idx = daimodel::cap(shapes);
    if (idx.empty()) { *error = "an outline of the sketch crosses itself, or a chamfer, fillet or draft leaves no face between two loops"; return false; }
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        const V3 a = points[idx[t]], b = points[idx[t + 1]], c = points[idx[t + 2]];
        if (reversed) push(out, { a, c, b }, tag);
        else push(out, { a, b, c }, tag);
    }
    return true;
}

}  // namespace

bool mesh_layers(const Layers &layers, Body &out, std::string *error) {
    Body body;
    const size_t count = layers.rings.size(), bands = layers.closed ? count : count - 1;
    for (size_t band = 0; band < bands; ++band) {
        const Rings &low = layers.rings[band], &high = layers.rings[(band + 1) % count];
        for (size_t loop = 0; loop < low.size(); ++loop) {
            const size_t n = low[loop].size();
            for (size_t i = 0; i < n; ++i)
                push(body, { low[loop][i], low[loop][(i + 1) % n], high[loop][(i + 1) % n], high[loop][i] },
                     layers.tags[band][loop][i]);
        }
    }
    if (!layers.closed) {
        if (!cap_faces(layers.rings.front(), layers.first_flat, true, layers.first_tag, body, error)) return false;
        if (!cap_faces(layers.rings.back(), layers.last_flat, false, layers.last_tag, body, error)) return false;
    }
    /* Which way the layers were stacked decides the winding; outward it must be. */
    if (signed_volume(body) < 0) turn_inside_out(body);
    out.polys.insert(out.polys.end(), body.polys.begin(), body.polys.end());
    return true;
}

}  // namespace daicad

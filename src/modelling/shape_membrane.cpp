// A thin closed sheet stretched between ribs (finger bones): wings, fins,
// leaves. Its skin weights come from the ribs, so it folds with them.
#include "shapes.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kPi = 3.14159265358979323846;

struct Sheet {
    double thickness, sag, scallop;
    int    nu, ns;   /* subdivisions along the ribs and between them */
};

/* A panel lies between two ribs. Its root edge is the straight line between
 * their starts, or follows `front`: an arm that bends at the elbow. */
struct Panel {
    const Path &a, &b;
    const Path *front;
};

/* The panel's flat normal, pointing up so that "sag" hangs downward. */
V3 panel_normal(const Path &a, const Path &b) {
    const V3 root = lerp(a.position(0), b.position(0), 0.5);
    V3 n = normalise(cross(sub(a.position(1), root), sub(b.position(1), root)));
    return n.y < 0 ? mul(n, -1.0) : n;
}

void add_vertex(TriMesh &m, V3 p, const Weights &w, double u, double s) {
    m.pos.push_back(p);
    m.skin.push_back(w);
    m.uv.push_back(Uv{ { static_cast<float>(s), static_cast<float>(u) } });
}

/* Two layers of the panel, one on each side of the mid surface. */
void add_layers(TriMesh &m, const Panel &panel, const Sheet &cfg) {
    const Path &a = panel.a, &b = panel.b;
    const V3 normal = panel_normal(a, b);
    for (int side = 0; side < 2; ++side) {
        const double offset = (side == 0 ? 0.5 : -0.5) * cfg.thickness;
        for (int i = 0; i <= cfg.nu; ++i)
            for (int k = 0; k <= cfg.ns; ++k) {
                const double s = static_cast<double>(k) / cfg.ns;
                /* the scallop pulls the free edge back between the ribs */
                const double u = static_cast<double>(i) / cfg.nu * (1 - cfg.scallop * std::sin(kPi * s));
                V3 p = lerp(a.position(u), b.position(u), s);
                Weights w = blend_weights(a.weights(u), b.weights(u), s);
                if (panel.front) {
                    const double left = 1 - static_cast<double>(i) / cfg.nu;
                    const V3 straight = lerp(a.position(0), b.position(0), s);
                    p = add(p, mul(sub(panel.front->position(s), straight), left));
                    w = blend_weights(w, panel.front->weights(s), left);
                }
                p = add(p, mul(normal, offset - cfg.sag * std::sin(kPi * s) * u));
                add_vertex(m, p, w, u, s);
            }
    }
}

/* Orientation is fixed afterwards from the sign of the volume, so every
 * stitch here only has to be consistent. */
void quad(TriMesh &m, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    m.idx.insert(m.idx.end(), { a, b, c, a, c, d });
}

TriMesh stretch(const Panel &panel, const Sheet &cfg) {
    TriMesh m;
    add_layers(m, panel, cfg);
    const int row = cfg.ns + 1, layer = row * (cfg.nu + 1);
    auto top = [row](int i, int k) { return static_cast<uint32_t>(i * row + k); };
    auto bot = [&](int i, int k) { return top(i, k) + static_cast<uint32_t>(layer); };
    for (int i = 0; i < cfg.nu; ++i)
        for (int k = 0; k < cfg.ns; ++k) {
            quad(m, top(i, k), top(i + 1, k), top(i + 1, k + 1), top(i, k + 1));
            quad(m, bot(i, k), bot(i, k + 1), bot(i + 1, k + 1), bot(i + 1, k));
        }
    for (int k = 0; k < cfg.ns; ++k) {   /* root and free edge */
        quad(m, top(0, k), top(0, k + 1), bot(0, k + 1), bot(0, k));
        quad(m, top(cfg.nu, k + 1), top(cfg.nu, k), bot(cfg.nu, k), bot(cfg.nu, k + 1));
    }
    for (int i = 0; i < cfg.nu; ++i) {   /* along the two ribs */
        quad(m, top(i + 1, 0), top(i, 0), bot(i, 0), bot(i + 1, 0));
        quad(m, top(i, cfg.ns), top(i + 1, cfg.ns), bot(i + 1, cfg.ns), bot(i, cfg.ns));
    }
    TriMesh welded = weld(m, 1e-5);
    /* weld drops UVs; a gradient material reads u = across, v = outward */
    welded.uv.assign(welded.pos.size(), Uv{ { 0.5f, 0.5f } });
    double volume = 0;
    for (size_t t = 0; t < welded.triangle_count(); ++t)
        volume += dot(welded.pos[welded.idx[t * 3]], face_normal(welded, t));
    if (volume < 0)
        for (size_t t = 0; t < welded.idx.size(); t += 3) std::swap(welded.idx[t + 1], welded.idx[t + 2]);
    compute_normals(welded, 50);
    return welded;
}

} // namespace

bool build_membrane(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    const Json *ribs = spec.get("ribs");
    if (!ribs || ribs->size() < 2) return fail(err, "membrane needs at least two \"ribs\"");
    std::vector<Path> paths(ribs->size());
    for (size_t i = 0; i < ribs->size(); ++i)
        if (!read_path(ribs->at(i), ctx.skeleton, paths[i], err)) return false;
    Sheet cfg;
    cfg.thickness = std::max(0.002, number(spec, "thickness", 0.02));
    cfg.sag = number(spec, "sag", 0.05);
    cfg.scallop = number(spec, "scallop", 0.2);
    cfg.nu = std::max(2, integer(spec, "rows", 12));
    cfg.ns = std::max(2, integer(spec, "columns", 6));
    const Json *fronts = spec.get("fronts");
    for (size_t i = 0; i + 1 < paths.size(); ++i) {
        Path front;
        const Json *list = fronts && i < fronts->size() ? fronts->at(i) : nullptr;
        const bool bent = list && list->type == Json::ARRAY;
        if (bent && !read_path(list, ctx.skeleton, front, err)) return false;
        append(out, stretch({ paths[i], paths[i + 1], bent ? &front : nullptr }, cfg));
    }
    bool skinned = false;
    for (const Path &p : paths)
        for (int j : p.joints) skinned = skinned || j >= 0;
    if (!skinned) out.skin.clear();
    return true;
}

} // namespace daimodel
